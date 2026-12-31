#include "core/Module.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <string>

// Provided by the MSVC linker: the start of the module this code is linked into,
// which is the mod's ASI rather than the game executable.
extern "C" IMAGE_DOS_HEADER __ImageBase;

namespace parallax
{
    namespace
    {
        // The folder of a loaded file: nullptr stands for the program.
        std::filesystem::path FolderOf(HMODULE module)
        {
            std::wstring path(MAX_PATH, L'\0');
            for (;;)
            {
                const DWORD length = GetModuleFileNameW(module, path.data(), static_cast<DWORD>(path.size()));
                if (length == 0)
                {
                    return {};
                }
                if (length < path.size())
                {
                    path.resize(length);
                    return std::filesystem::path(path).parent_path();
                }
                // The path didn't fit: grow the buffer and try again.
                path.resize(path.size() * 2);
            }
        }
    }

    std::filesystem::path ModuleDirectory()
    {
        return FolderOf(reinterpret_cast<HMODULE>(&__ImageBase));
    }

    std::filesystem::path AssetDirectory()
    {
        return ModuleDirectory() / "ParallaxHUD";
    }

    std::filesystem::path ProgramDirectory()
    {
        return FolderOf(nullptr);
    }

    std::filesystem::path DirectoryOf(const wchar_t* file)
    {
        const HMODULE module = GetModuleHandleW(file);
        return module ? FolderOf(module) : std::filesystem::path{};
    }

    bool ProgramEnds()
    {
        using Asks = BOOLEAN(NTAPI*)();
        static const auto asks = []
        {
            const HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
            return ntdll ? reinterpret_cast<Asks>(GetProcAddress(ntdll, "RtlDllShutdownInProgress")) : nullptr;
        }();
        return asks && asks();
    }
}
