#include "games/sa/Panorama.h"

#include <plugin.h>
#include <safetyhook.hpp>
#include <CCamera.h>
#include <CClock.h>
#include <CHud.h>
#include <CPlayerPed.h>
#include <CStreaming.h>
#include <CTheScripts.h>
#include <CWeather.h>
#include <CWorld.h>
#include <common.h>

#include <chrono>
#include <cstdint>

#include "core/Log.h"

namespace parallax::sa::panorama
{
    namespace
    {
        // CTheScripts::Process runs every active script one step. The game calls it from several places:
        // while initialising a game, every frame, after loading a save, at interior entrances.
        constexpr std::uintptr_t kProcessScripts = 0x46A000;

        // The hidden player waits high above Downtown Los Santos. Collision, map objects, pedestrians
        // and vehicles are loaded around the player, so every shot has to stay near this point.
        const CVector kHiddenPlayerPosition{1550.0f, -1320.0f, 300.0f};

        constexpr unsigned char kSceneHour = 19; // golden hour
        constexpr short kFadeToVisible = 1;      // CCamera::Fade direction: 0 fades to black, 1 back to the picture

        // Running:      scripts run normally.
        // AllowOneTick: the next step is allowed. When a new game starts, the main script's first step
        //               creates the player and sets up the world; the intro mission only starts later.
        // OnHold:       no script runs.
        enum class Story
        {
            Running,
            AllowOneTick,
            OnHold,
        };

        // A function-local static, not a global: InlineHook has a non-constant constructor, and a global
        // could be constructed after the plugin object has already called Install(). It would then wipe
        // the installed hook's state while the game's code still jumps into ProcessScripts.
        SafetyHookInline& ProcessScriptsHook()
        {
            static SafetyHookInline hook;
            return hook;
        }

        Story gStory = Story::Running;
        bool gActive = false;
        Viewpoint gCurrentView;

        // Replaces the start of CTheScripts::Process. The hook moved the function's first instructions
        // into a "trampoline"; ccall() runs them and continues into the rest of the original function.
        void __cdecl ProcessScripts()
        {
            switch (gStory)
            {
            case Story::Running:
                ProcessScriptsHook().ccall<void>();
                return;

            case Story::AllowOneTick:
            {
                gStory = Story::OnHold;
                const auto started = std::chrono::steady_clock::now();
                ProcessScriptsHook().ccall<void>();
                const auto took = std::chrono::duration_cast<std::chrono::milliseconds>(
                    std::chrono::steady_clock::now() - started);
                log::Info("Story: first step took {} ms, now on hold", took.count());
                return;
            }

            case Story::OnHold:
                return;
            }
        }
    }

    // Prototype shot: East Los Santos, looking at Downtown with Vinewood behind it.
    const Viewpoint kOpeningView{{1900.0f, -1700.0f, 75.0f}, {1550.0f, -1320.0f, 60.0f}};

    void Install()
    {
        SafetyHookInline& hook = ProcessScriptsHook();
        hook = safetyhook::create_inline(reinterpret_cast<void*>(kProcessScripts),
                                         reinterpret_cast<void*>(&ProcessScripts));
        if (!hook)
        {
            log::Error("Couldn't hook CTheScripts::Process at 0x{:X}: the panorama is disabled", kProcessScripts);
            return;
        }

        // Loading a save or starting a new game restarts the game. Let the story run before the restart,
        // because the restart and the save loading run scripts themselves.
        plugin::Events::reInitGameEvent.before += []
        {
            if (gStory != Story::Running)
            {
                gStory = Story::Running;
                gActive = false;
                // Give back what the panorama hid; the save or the new game sets the rest.
                CTheScripts::bDisplayHud = true;
                CHud::bScriptDontDisplayRadar = false;
                log::Info("Game restarting: story released, panorama ended");
            }
        };

        // Hide help boxes, such as the respect notice the new game posts at the start.
        plugin::Events::gameProcessEvent += []
        {
            if (gActive && CHud::m_pHelpMessage[0] != '\0')
            {
                CHud::SetHelpMessage(nullptr, true, false, false);
            }
        };
    }

    bool PrepareWorld()
    {
        if (!ProcessScriptsHook())
        {
            return false;
        }
        gStory = Story::AllowOneTick;
        return true;
    }

    void OnWorldReady()
    {
        if (gStory == Story::Running || gActive)
        {
            return;
        }
        gActive = true;

        CPlayerPed* player = FindPlayerPed();
        if (player)
        {
            // The same as the script command SET_PLAYER_CONTROL off: controls disabled, invulnerable,
            // police and gangs leave the player alone.
            CWorld::Players[0].MakePlayerSafe(true, 10.0f);
            player->bIsVisible = false;
            player->bDontApplySpeed = true; // Hangs in place instead of falling.
            player->Teleport(kHiddenPlayerPosition, false);
        }
        else
        {
            log::Warning("No player in the panorama world: the area around the view may not load");
        }
        CStreaming::LoadScene(&kOpeningView.lookAt);

        CClock::SetGameClock(kSceneHour, 0, CClock::CurrentDay);
        CWeather::ForceWeatherNow(WEATHER_SUNNY_LA);

        CTheScripts::bDisplayHud = false;
        CHud::bScriptDontDisplayRadar = true;

        // The same as SET_FIXED_CAMERA_POSITION and POINT_CAMERA_AT_POINT in the game's scripts.
        const CVector noOffset{0.0f, 0.0f, 0.0f};
        TheCamera.SetCamPositionForFixedMode(&kOpeningView.position, &noOffset);
        TheCamera.TakeControlNoEntity(&kOpeningView.lookAt, SWITCHTYPE_JUMPCUT, 1);
        gCurrentView = kOpeningView;

        // Starting a game fades the screen to black; normally the story fades it back in.
        TheCamera.Fade(1.0f, kFadeToVisible);

        log::Info("Panorama started ({})", player ? "player hidden" : "no player");
    }

    void FlyTo(const Viewpoint& view, float durationMs)
    {
        if (!gActive)
        {
            return;
        }

        // The same as the script commands CAMERA_SET_VECTOR_MOVE and CAMERA_SET_VECTOR_TRACK:
        // the camera position and the point it looks at both move from the current shot to the new one.
        // Both functions take the destination first. "Persist" keeps the camera there once it arrives.
        CVector fromPosition = gCurrentView.position;
        CVector fromLookAt = gCurrentView.lookAt;
        CVector toPosition = view.position;
        CVector toLookAt = view.lookAt;
        TheCamera.m_bCameraPersistPosition = true;
        TheCamera.m_bCameraPersistTrack = true;
        TheCamera.VectorMoveLinear(&toPosition, &fromPosition, durationMs, true);
        TheCamera.VectorTrackLinear(&toLookAt, &fromLookAt, durationMs, true);

        gCurrentView = view;
    }

    bool IsActive()
    {
        return gActive;
    }
}
