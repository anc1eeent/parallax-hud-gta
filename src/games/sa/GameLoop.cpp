#include "games/sa/GameLoop.h"

#include <plugin.h>
#include <safetyhook.hpp>

#include <cstdint>
#include <vector>

#include "core/Guard.h"
#include "core/Log.h"
#include "core/Watch.h"
#include "games/sa/Hooks.h"

namespace parallax::sa::game_loop
{
    namespace
    {
        constexpr std::uintptr_t kProcess = 0x53BEE0; // CGame::Process

        struct Task
        {
            const char* name;
            Handler run;
        };

        // Function-local statics, constructed on first use (see Panorama.cpp for why).
        std::vector<Task>& TasksBefore()
        {
            static std::vector<Task> tasks;
            return tasks;
        }

        std::vector<Task>& TasksAfter()
        {
            static std::vector<Task> tasks;
            return tasks;
        }

        SafetyHookInline& ProcessHook()
        {
            static SafetyHookInline hook;
            return hook;
        }

        void RunAll(const std::vector<Task>& tasks)
        {
            for (const Task& task : tasks)
            {
                Guarded(task.name, task.run);
            }
        }

        std::vector<Task>& TasksBeforeExit()
        {
            static std::vector<Task> tasks;
            return tasks;
        }

        // The only call of CGame::Shutdown, right after the last frame. SA-MP puts its own code into that function, which
        // leaves the server and ends the program. Then Windows only lets every library destroy what it still has, and
        // freeing textures at that point can crash.
        auto& ShutdownEvent()
        {
            static plugin::CdeclEvent<plugin::AddressList<0x748E6B, plugin::H_CALL>, plugin::PRIORITY_BEFORE,
                                      plugin::ArgPickNone, void()>
                event;
            return event;
        }

        // What the game calls next, with the world and the sound gone: FreeVideoModeList. Mods such as MixSets, with its
        // SkipShutdown, take the call above out, so that the game closes faster. They leave this one.
        auto& LateShutdownEvent()
        {
            static plugin::CdeclEvent<plugin::AddressList<0x748E7A, plugin::H_CALL>, plugin::PRIORITY_BEFORE,
                                      plugin::ArgPickNone, void()>
                event;
            return event;
        }

        bool gHasClosed = false;

        void Exit(bool isLate = false)
        {
            if (!gHasClosed)
            {
                constexpr std::uintptr_t kGameState = 0xC8D4C0;
                constexpr int kPlaying = 9; // otherwise there is no world that the game could close
                if (isLate && *reinterpret_cast<const int*>(kGameState) == kPlaying)
                {
                    log::Info("Another mod lets the game skip its own shutdown");
                }
                watch::Stop();
                RunAll(TasksBeforeExit());
                gHasClosed = true;
                log::Info("{}, and the mod has freed its video memory", log::kClosedMark);
            }
        }

        void Begin()
        {
            watch::Beat();
            RunAll(TasksBefore());
        }

        void __cdecl Process()
        {
            Begin();
            {
                const watch::Phase phase("moving the world on");
                ProcessHook().ccall<void>();
            }
            RunAll(TasksAfter());
            watch::SetPhase("drawing"); // or waiting for the next frame
        }
    }

    void Install()
    {
        if (!hooks::Create(ProcessHook(), kProcess, reinterpret_cast<void*>(&Process), "CGame::Process"))
        {
            log::Warning("Couldn't hook CGame::Process: with SA-MP the menus won't get any keys");
            plugin::Events::gameProcessEvent.before += [] { Begin(); };
            plugin::Events::gameProcessEvent += [] { RunAll(TasksAfter()); };
        }
        ShutdownEvent() += [] { Exit(); };
        LateShutdownEvent() += [] { Exit(true); };
        plugin::Events::shutdownRwEvent += [] { Exit(); }; // if another mod has changed that call
    }

    void BeforeFrame(const char* name, Handler handler)
    {
        TasksBefore().push_back({name, handler});
    }

    void AfterFrame(const char* name, Handler handler)
    {
        TasksAfter().push_back({name, handler});
    }

    void BeforeExit(const char* name, Handler handler)
    {
        TasksBeforeExit().push_back({name, handler});
    }
    bool HasClosed()
    {
        return gHasClosed;
    }
}
