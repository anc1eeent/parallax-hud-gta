#include "games/sa/Panorama.h"

#include <plugin.h>
#include <safetyhook.hpp>
#include <CCamera.h>
#include <CClock.h>
#include <CHud.h>
#include <CMenuManager.h>
#include <CPlayerPed.h>
#include <CStreaming.h>
#include <CTheScripts.h>
#include <CWeather.h>
#include <CWorld.h>
#include <common.h>

#include <chrono>
#include <cstdint>

#include "core/Log.h"
#include "games/sa/StartupLoad.h"

namespace parallax::sa::panorama
{
    namespace
    {
        // CTheScripts::Process runs every active script one step. The game calls it from several places:
        // while initialising a game, every frame, after loading a save, at interior entrances.
        constexpr std::uintptr_t kProcessScripts = 0x46A000;
        // CMenuManager::CheckForMenuClosing opens the pause menu when Esc is pressed, among other things.
        constexpr std::uintptr_t kCheckForMenuClosing = 0x576B70;

        constexpr short kFadeToVisible = 1; // CCamera::Fade direction: 0 fades to black, 1 back to the picture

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

        SafetyHookInline& MenuClosingHook()
        {
            static SafetyHookInline hook;
            return hook;
        }

        Story gStory = Story::Running;
        bool gActive = false;
        View gView = View::Main;
        bool gHasFlown = false; // the camera has flown at least once since the scene was shown

        // Function-local for the same reason as the hook: it holds strings, so it isn't a constant.
        scenes::Setup& CurrentSetup()
        {
            static scenes::Setup setup;
            return setup;
        }

        const scenes::Shot& ShotOf(View view)
        {
            return view == View::Story ? CurrentSetup().scene.story : CurrentSetup().scene.main;
        }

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

        // Replaces CMenuManager::CheckForMenuClosing. While the panorama is on and no menu is open or
        // requested, Esc belongs to the start screen (it means Back), so the pause menu must not open.
        // In every other case, including when the mod itself opens a stock page, the game's code runs.
        void __fastcall CheckForMenuClosing(CMenuManager* menu, void*)
        {
            if (gActive && !menu->m_bMenuActive && !menu->m_bShutDownFrontEndRequested &&
                !menu->m_bStartUpFrontEndRequested)
            {
                return;
            }
            MenuClosingHook().thiscall<void>(menu);
        }
    }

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

        MenuClosingHook() = safetyhook::create_inline(reinterpret_cast<void*>(kCheckForMenuClosing),
                                                      reinterpret_cast<void*>(&CheckForMenuClosing));
        if (!MenuClosingHook())
        {
            log::Warning("Couldn't hook CMenuManager::CheckForMenuClosing: "
                         "Esc can open the pause menu on the start screen");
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

        plugin::Events::gameProcessEvent += []
        {
            if (!gActive)
            {
                return;
            }
            // Hide help boxes, such as the respect notice the new game posts at the start.
            if (CHud::m_pHelpMessage[0] != '\0')
            {
                CHud::SetHelpMessage(nullptr, true, false, false);
            }
            // Hold the clock, so a sunset scene doesn't turn into night while the player reads the menu.
            const scenes::Setup& setup = CurrentSetup();
            CClock::SetGameClock(static_cast<unsigned char>(setup.hour), static_cast<unsigned char>(setup.minute),
                                 CClock::CurrentDay);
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
        }
        else
        {
            log::Warning("No player in the panorama world: the area around the view may not load");
        }

        CTheScripts::bDisplayHud = false;
        CHud::bScriptDontDisplayRadar = true;

        Show(scenes::Choose(startup::MostRecentSave()));

        // Starting a game fades the screen to black; normally the story fades it back in.
        TheCamera.Fade(1.0f, kFadeToVisible);

        log::Info("Panorama started ({})", player ? "player hidden" : "no player");
    }

    void Show(const scenes::Setup& setup)
    {
        if (!gActive)
        {
            return;
        }
        CurrentSetup() = setup;
        const scenes::Scene& scene = CurrentSetup().scene;

        // The world loads around the player, so the hidden player moves to the scene first, and the
        // area the camera looks at is loaded before the first frame shows it.
        if (CPlayerPed* player = FindPlayerPed())
        {
            player->Teleport(scene.player, false);
        }
        CVector lookAt = scene.main.lookAt;
        CStreaming::LoadScene(&lookAt);

        CClock::SetGameClock(static_cast<unsigned char>(setup.hour), static_cast<unsigned char>(setup.minute),
                             CClock::CurrentDay);
        CWeather::ForceWeatherNow(setup.weather);

        // Stop a flight that may still be under way, then cut to the main shot. The same as
        // SET_FIXED_CAMERA_POSITION and POINT_CAMERA_AT_POINT in the game's scripts.
        TheCamera.m_bVecMoveLinearProcessed = false;
        TheCamera.m_bVecTrackLinearProcessed = false;
        TheCamera.m_bCameraPersistPosition = false;
        TheCamera.m_bCameraPersistTrack = false;
        CVector position = scene.main.position;
        const CVector noOffset{0.0f, 0.0f, 0.0f};
        TheCamera.SetCamPositionForFixedMode(&position, &noOffset);
        TheCamera.TakeControlNoEntity(&lookAt, SWITCHTYPE_JUMPCUT, 1);
        gView = View::Main;
        gHasFlown = false;
    }

    const scenes::Setup& Current()
    {
        return CurrentSetup();
    }

    void FlyTo(View view, float durationMs)
    {
        if (!gActive || view == gView)
        {
            return;
        }

        // The same as the script commands CAMERA_SET_VECTOR_MOVE and CAMERA_SET_VECTOR_TRACK:
        // the camera position and the point it looks at both move from the current shot to the new one.
        // Both functions take the destination first. "Persist" keeps the camera there once it arrives.
        // The flight starts where the camera really is and where it really looks, which may be partway
        // through another flight. m_vecTrackLinear is the point a flight has reached; it stays at the end
        // point after landing, but means nothing before the first flight.
        CVector fromPosition = TheCamera.m_mCameraMatrix.GetPosition();
        CVector fromLookAt = gHasFlown ? TheCamera.m_vecTrackLinear : ShotOf(gView).lookAt;
        CVector toPosition = ShotOf(view).position;
        CVector toLookAt = ShotOf(view).lookAt;
        TheCamera.m_bCameraPersistPosition = true;
        TheCamera.m_bCameraPersistTrack = true;
        TheCamera.VectorMoveLinear(&toPosition, &fromPosition, durationMs, true);
        TheCamera.VectorTrackLinear(&toLookAt, &fromLookAt, durationMs, true);

        gView = view;
        gHasFlown = true;
    }

    bool IsActive()
    {
        return gActive;
    }
}
