#include "core/Crash.h"

#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <psapi.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>

#include "core/Guard.h"
#include "core/Log.h"

namespace parallax::crash
{
    namespace
    {
        using log::Level;
        using log::WriteSafely;
        using Address = std::uintptr_t;

        constexpr DWORD kCppError = 0xE06D7363;       // an exception of C++ that nobody has caught
        constexpr DWORD kHeapCorruption = 0xC0000374; // STATUS_HEAP_CORRUPTION

        // The other programs that want to know about crashes, in the order in which the mod has taken their place.
        constinit std::array<std::atomic<LPTOP_LEVEL_EXCEPTION_FILTER>, 8> gOthers{};
        constinit std::atomic<int> gOtherCount = 0;
        constinit std::atomic<int> gDepth = 0;
        constinit std::atomic<bool> gIsReporting = false;
        constinit std::atomic<bool> gHasCrashed = false;
        constinit DWORD gGameThread = 0;
        constinit void* gListener = nullptr; // for OnError()
        constinit std::array<Describe, 4> gDescriptions{};
        constinit std::array<std::atomic<Address>, 12> gNoticed{}; // the places of the errors that had their line

        // --- Places ---------------------------------------------------------------------------------------

        bool Look(Address address, MEMORY_BASIC_INFORMATION& region)
        {
            return VirtualQuery(reinterpret_cast<const void*>(address), &region, sizeof(region)) == sizeof(region) &&
                   region.State == MEM_COMMIT;
        }

        bool CanRun(const MEMORY_BASIC_INFORMATION& region)
        {
            constexpr DWORD kCode = PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY;
            return (region.Protect & kCode) != 0 && (region.Protect & PAGE_GUARD) == 0;
        }

        bool Contains(const MEMORY_BASIC_INFORMATION& region, Address address)
        {
            const Address begin = reinterpret_cast<Address>(region.BaseAddress);
            return address >= begin && address - begin < region.RegionSize;
        }

        // A call of the processor stands right before the address that it leaves on the stack.
        bool FollowsCall(Address address, const MEMORY_BASIC_INFORMATION& region)
        {
            constexpr Address kLongest = 7;
            if (address - reinterpret_cast<Address>(region.BaseAddress) < kLongest || region.Protect == PAGE_EXECUTE)
            {
                return false;
            }
            const auto* code = reinterpret_cast<const unsigned char*>(address);
            const auto isIndirect = [code](int length)
            {
                return code[-length] == 0xFF && ((code[1 - length] >> 3) & 7) == 2;
            };
            return code[-5] == 0xE8 || isIndirect(2) || isIndirect(3) || isIndirect(4) || isIndirect(6) || isIndirect(7);
        }

        // --- The stack ------------------------------------------------------------------------------------

        // Calls `found` for everything on the stack that looks like the way back into a function. Most of the game's
        // functions leave no chain to follow, so this also finds the remains of calls that are over.
        template <class Found>
        void SearchStack(Address from, Found found)
        {
            constexpr Address kMostBytes = 24 * 1024;
            MEMORY_BASIC_INFORMATION stack{};
            from &= ~static_cast<Address>(sizeof(Address) - 1);
            if (!Look(from, stack))
            {
                return;
            }
            const Address end =
                std::min<Address>(reinterpret_cast<Address>(stack.BaseAddress) + stack.RegionSize, from + kMostBytes);
            MEMORY_BASIC_INFORMATION region{};
            bool isCode = false;
            Address last = 0;
            for (Address at = from; at + sizeof(Address) <= end; at += sizeof(Address))
            {
                const Address value = *reinterpret_cast<const Address*>(at);
                if (value < 0x10000 || value == last || Contains(stack, value))
                {
                    continue;
                }
                if (!Contains(region, value))
                {
                    if (!Look(value, region))
                    {
                        region = {};
                        continue;
                    }
                    isCode = CanRun(region);
                }
                if (isCode && FollowsCall(value, region))
                {
                    last = value;
                    if (!found(value))
                    {
                        return;
                    }
                }
            }
        }

        struct Calls
        {
            std::array<Address, 40> all{};
            std::size_t count = 0;
        };
        Calls FindCalls(Address from)
        {
            Calls calls;
            SearchStack(from, [&](Address address)
            {
                calls.all[calls.count] = address;
                return ++calls.count < calls.all.size();
            });
            return calls;
        }

        void WriteCalls(Level level, const Calls& calls)
        {
            WriteSafely(level, "The way there, the last call first. Some of these calls can be over already:");
            for (std::size_t i = 0; i < calls.count; ++i)
            {
                WriteSafely(level, "    %s", PlaceOf(reinterpret_cast<const void*>(calls.all[i])).text);
            }
        }

        // The same in one line.
        struct ShortStack
        {
            char text[480];
        };
        ShortStack DescribeStack(Address from)
        {
            constexpr int kMostCalls = 6;
            ShortStack stack{};
            std::size_t length = 0;
            int count = 0;
            SearchStack(from, [&](Address address)
            {
                const Place place = PlaceOf(reinterpret_cast<const void*>(address));
                const std::size_t room = sizeof(stack.text) - length;
                const int added = std::snprintf(stack.text + length, room, "%s%s", length == 0 ? "" : ", ", place.text);
                if (added < 0 || static_cast<std::size_t>(added) >= room)
                {
                    return false;
                }
                length += static_cast<std::size_t>(added);
                return ++count < kMostCalls;
            });
            return stack;
        }

#if defined(_M_IX86) || defined(__i386__)
        Address StackOf(const CONTEXT& context)
        {
            return context.Esp;
        }

        Address CodeOf(const CONTEXT& context)
        {
            return context.Eip;
        }
#else
        Address StackOf(const CONTEXT& context)
        {
            return static_cast<Address>(context.Rsp);
        }

        Address CodeOf(const CONTEXT& context)
        {
            return static_cast<Address>(context.Rip);
        }
#endif

        // --- Errors ---------------------------------------------------------------------------------------

        const char* NameOf(DWORD code)
        {
            switch (code)
            {
            case EXCEPTION_ACCESS_VIOLATION:
                return "access violation";
            case EXCEPTION_IN_PAGE_ERROR:
                return "a file couldn't be read into memory";
            case EXCEPTION_ILLEGAL_INSTRUCTION:
                return "illegal instruction";
            case EXCEPTION_PRIV_INSTRUCTION:
                return "forbidden instruction";
            case EXCEPTION_INT_DIVIDE_BY_ZERO:
                return "division by zero";
            case EXCEPTION_STACK_OVERFLOW:
                return "the stack is full";
            case EXCEPTION_BREAKPOINT:
                return "breakpoint";
            case EXCEPTION_NONCONTINUABLE_EXCEPTION:
                return "went on after a deadly error";
            case kHeapCorruption:
                return "the memory of the program is damaged";
            case kCppError:
                return "an exception that nobody has caught";
            default:
                return "error";
            }
        }

        // Errors after which a program hardly ever goes on.
        bool IsSerious(DWORD code)
        {
            switch (code)
            {
            case EXCEPTION_ACCESS_VIOLATION:
            case EXCEPTION_IN_PAGE_ERROR:
            case EXCEPTION_ILLEGAL_INSTRUCTION:
            case EXCEPTION_PRIV_INSTRUCTION:
            case EXCEPTION_INT_DIVIDE_BY_ZERO:
            case EXCEPTION_STACK_OVERFLOW:
            case EXCEPTION_NONCONTINUABLE_EXCEPTION:
            case kHeapCorruption:
                return true;
            default:
                return false;
            }
        }

        struct Error
        {
            char text[224];
        };
        Error DescribeError(const EXCEPTION_RECORD& record)
        {
            char access[48] = "";
            if ((record.ExceptionCode == EXCEPTION_ACCESS_VIOLATION || record.ExceptionCode == EXCEPTION_IN_PAGE_ERROR) &&
                record.NumberParameters >= 2)
            {
                const ULONG_PTR kind = record.ExceptionInformation[0];
                std::snprintf(access, sizeof(access), ", %s 0x%08lX",
                              kind == 0 ? "reading" : kind == 1 ? "writing" : "running",
                              static_cast<unsigned long>(record.ExceptionInformation[1]));
            }
            Error error;
            std::snprintf(error.text, sizeof(error.text), "%s (0x%08lX) at %s%s", NameOf(record.ExceptionCode),
                          static_cast<unsigned long>(record.ExceptionCode), PlaceOf(record.ExceptionAddress).text, access);
            return error;
        }

        // --- Reports --------------------------------------------------------------------------------------

        void WriteReport(const char* error, const CONTEXT* context, Address stack)
        {
            gHasCrashed = true;
            WriteSafely(Level::Crash, "%s%s, in %s", log::kCrashMark.data(), error,
                        GetCurrentThreadId() == gGameThread ? "the thread of the game" : "another thread than the game's");
#if defined(_M_IX86) || defined(__i386__)
            if (context)
            {
                WriteSafely(Level::Crash,
                            "eax %08lX  ebx %08lX  ecx %08lX  edx %08lX  esi %08lX  edi %08lX  ebp %08lX  esp %08lX",
                            context->Eax, context->Ebx, context->Ecx, context->Edx, context->Esi, context->Edi, context->Ebp,
                            context->Esp);
            }
#else
            static_cast<void>(context);
#endif
            const char* work = CurrentWork();
            WriteSafely(Level::Crash, work ? "ParallaxHUD was at work: %s" : "ParallaxHUD wasn't at work", work);
            for (const Describe describe : gDescriptions)
            {
                if (describe)
                {
                    describe();
                }
            }
            const Room room = FindRoom();
            WriteSafely(Level::Crash, "Memory that the game could still get: %u MB, the largest piece %u MB", room.free,
                        room.largest);
            WriteCalls(Level::Crash, FindCalls(stack));
        }

        LONG CALLBACK OnUnhandled(EXCEPTION_POINTERS* error)
        {
            // The others may ask in their turn whoever was there before them, and that can be this function. It then goes on
            // to the next one. An error in the report itself comes here a second time too.
            const int depth = gDepth++;
            if (depth == 0)
            {
                gIsReporting = true;
                const CONTEXT& context = *error->ContextRecord;
                WriteReport(DescribeError(*error->ExceptionRecord).text, &context, StackOf(context));
                gIsReporting = false;
            }
            const int next = gOtherCount - 1 - depth;
            const LONG result = next >= 0 ? gOthers[static_cast<std::size_t>(next)].load()(error) : EXCEPTION_CONTINUE_SEARCH;
            --gDepth;
            return result;
        }

        LONG CALLBACK OnError(EXCEPTION_POINTERS* error)
        {
            const EXCEPTION_RECORD& record = *error->ExceptionRecord;
            if (!IsSerious(record.ExceptionCode) || gIsReporting)
            {
                return EXCEPTION_CONTINUE_SEARCH;
            }
            const Address address = reinterpret_cast<Address>(record.ExceptionAddress);
            for (std::atomic<Address>& noticed : gNoticed)
            {
                Address none = 0;
                if (noticed == address)
                {
                    break; // had its line
                }
                if (noticed.compare_exchange_strong(none, address))
                {
                    WriteSafely(Level::Warning, "Error in the game: %s. It goes on if a mod handles this. Called from %s",
                                DescribeError(record).text, DescribeStack(StackOf(*error->ContextRecord)).text);
                    break;
                }
            }
            return EXCEPTION_CONTINUE_SEARCH;
        }

        // The mod gives up: nothing could catch an exception in it, or the library of C++ has found something impossible.
        void WriteOwnError(const char* error)
        {
            if (!gIsReporting.exchange(true))
            {
                const char here = 0; // RtlCaptureContext() crashes in functions without a frame pointer
                WriteReport(error, nullptr, reinterpret_cast<Address>(&here));
            }
        }

        [[noreturn]] void OnTerminate()
        {
            WriteOwnError("an error in ParallaxHUD that nothing could catch");
            std::abort();
        }

        void OnInvalidParameter(const wchar_t*, const wchar_t*, const wchar_t*, unsigned int, std::uintptr_t)
        {
            WriteOwnError("ParallaxHUD has called a function of C++ with a wrong value");
            std::abort();
        }

        void OnPureCall()
        {
            WriteOwnError("ParallaxHUD has called a function of an object that is gone");
            std::abort();
        }
    }

    void Install()
    {
        gGameThread = GetCurrentThreadId();
        // When the stack is full, there has to be room for the report.
        ULONG room = 32 * 1024;
        SetThreadStackGuarantee(&room);
        gListener = AddVectoredExceptionHandler(0, &OnError); // after everybody else
        std::set_terminate(&OnTerminate);
        _set_invalid_parameter_handler(&OnInvalidParameter);
        _set_purecall_handler(&OnPureCall);
        Renew();
    }

    void Renew()
    {
        const LPTOP_LEVEL_EXCEPTION_FILTER other = SetUnhandledExceptionFilter(&OnUnhandled);
        const auto count = static_cast<std::size_t>(gOtherCount);
        if (!other || other == &OnUnhandled || count == gOthers.size() ||
            std::ranges::any_of(gOthers, [other](const auto& known) { return known == other; }))
        {
            return;
        }
        gOthers[count] = other;
        ++gOtherCount;
    }

    void AddDescription(Describe describe)
    {
        const auto free = std::ranges::find(gDescriptions, nullptr);
        if (free != gDescriptions.end())
        {
            *free = describe;
        }
    }

    bool IsInProgram(const void* address)
    {
        MEMORY_BASIC_INFORMATION region{};
        return Look(reinterpret_cast<Address>(address), region) && region.AllocationBase == GetModuleHandleW(nullptr);
    }

    Place PlaceOf(const void* address)
    {
        const Address number = reinterpret_cast<Address>(address);
        Place place;
        MEMORY_BASIC_INFORMATION region{};
        char path[512];
        // Unlike the list of modules this one needs no lock.
        if (!Look(number, region) || region.Type != MEM_IMAGE ||
            K32GetMappedFileNameA(GetCurrentProcess(), region.AllocationBase, path, sizeof(path)) == 0)
        {
            std::snprintf(place.text, sizeof(place.text), "0x%08lX (in no file)", static_cast<unsigned long>(number));
            return place;
        }
        const char* slash = std::strrchr(path, '\\');
        const char* name = slash ? slash + 1 : path;
        if (region.AllocationBase == GetModuleHandleW(nullptr))
        {
            std::snprintf(place.text, sizeof(place.text), "%.70s 0x%08lX", name, static_cast<unsigned long>(number));
        }
        else
        {
            std::snprintf(place.text, sizeof(place.text), "%.70s+0x%lx", name,
                          static_cast<unsigned long>(number - reinterpret_cast<Address>(region.AllocationBase)));
        }
        return place;
    }

    void WriteThread(Level level, void* thread)
    {
        CONTEXT context{};
        context.ContextFlags = CONTEXT_CONTROL;
        if (SuspendThread(thread) == static_cast<DWORD>(-1))
        {
            return;
        }
        // It may hold any lock now, so nothing is written before it goes on.
        const bool isKnown = GetThreadContext(thread, &context) != 0;
        const Calls calls = isKnown ? FindCalls(StackOf(context)) : Calls{};
        ResumeThread(thread);
        if (isKnown)
        {
            WriteSafely(level, "It is at %s", PlaceOf(reinterpret_cast<const void*>(CodeOf(context))).text);
            WriteCalls(level, calls);
        }
    }

    Room FindRoom()
    {
        SYSTEM_INFO system{};
        GetSystemInfo(&system);
        MEMORYSTATUSEX memory{};
        memory.dwLength = sizeof(memory);
        // With more than two gigabytes the system names the end of the first two only.
        const Address end = GlobalMemoryStatusEx(&memory)
                                ? static_cast<Address>(std::min<DWORDLONG>(memory.ullTotalVirtual, 0xFFFF0000u))
                                : reinterpret_cast<Address>(system.lpMaximumApplicationAddress);
        Address free = 0;
        Address largest = 0;
        MEMORY_BASIC_INFORMATION region{};
        for (Address at = 0x10000; at < end && VirtualQuery(reinterpret_cast<const void*>(at), &region, sizeof(region)) != 0;)
        {
            if (region.State == MEM_FREE)
            {
                free += region.RegionSize;
                largest = std::max<Address>(largest, region.RegionSize);
            }
            const Address next = reinterpret_cast<Address>(region.BaseAddress) + region.RegionSize;
            if (next <= at)
            {
                break;
            }
            at = next;
        }
        return {static_cast<unsigned int>(free >> 20), static_cast<unsigned int>(largest >> 20)};
    }

    // Mod Loader takes the mods out of memory before the program is over. An error after that would lead Windows into code
    // that is gone, which is the next error, and so on until the stack is full.
    void StopListening()
    {
        if (gListener)
        {
            RemoveVectoredExceptionHandler(gListener);
            gListener = nullptr;
        }
        const int others = gOtherCount;
        const LPTOP_LEVEL_EXCEPTION_FILTER next = others > 0 ? gOthers[static_cast<std::size_t>(others - 1)].load() : nullptr;
        const LPTOP_LEVEL_EXCEPTION_FILTER current = SetUnhandledExceptionFilter(next);
        if (current != &OnUnhandled)
        {
            SetUnhandledExceptionFilter(current); // somebody else has the place
        }
    }

    void OnProgramEnds(bool closed)
    {
        if (closed || gHasCrashed)
        {
            WriteSafely(Level::Info, "The program ends");
            return;
        }
        const char here = 0;
        WriteSafely(Level::Warning,
                    "The program ends although the game hasn't closed: a part of it has asked Windows for that");
        const char* work = CurrentWork();
        WriteSafely(Level::Warning, work ? "ParallaxHUD was at work: %s" : "ParallaxHUD wasn't at work", work);
        WriteCalls(Level::Warning, FindCalls(reinterpret_cast<Address>(&here)));
    }
}
