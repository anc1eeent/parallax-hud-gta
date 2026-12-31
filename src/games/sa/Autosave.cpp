#include "games/sa/Autosave.h"

#include <plugin.h>
#include <CCamera.h>
#include <CCutsceneMgr.h>
#include <CGame.h>
#include <CGangWars.h>
#include <CMenuManager.h>
#include <CPad.h>
#include <CPlayerPed.h>
#include <CStats.h>
#include <CTheScripts.h>
#include <CTimer.h>
#include <CWanted.h>
#include <CWorld.h>
#include <extensions/Screen.h>

#include <algorithm>
#include <chrono>
#include <optional>

#include "core/Guard.h"
#include "core/render/Canvas.h"
#include "core/render/Painter.h"
#include "games/sa/GameLoop.h"
#include "games/sa/GameStart.h"
#include "games/sa/Loading.h"
#include "games/sa/ModSettings.h"
#include "games/sa/Multiplayer.h"
#include "games/sa/Panorama.h"
#include "games/sa/Widgets.h"

namespace parallax::sa::autosave
{
    namespace
    {
        using Clock = std::chrono::steady_clock;

        constexpr unsigned short kMissionsPassed = 147; // eStats: STAT_MISSIONS_PASSED
        constexpr unsigned int kQuietMs = 3000;         // how long it has to be quiet first

        // Of the message that the game was saved.
        constexpr float kFadeMs = 250.0f;
        constexpr float kShownMs = 3000.0f;

        // Times are of the game's own clock, which stops in menus.
        struct State
        {
            std::optional<int> missions; // passed so far; nothing right after a game has begun
            bool wanted = false;         // waits for a quiet moment
            std::optional<unsigned int> quietSince;
            std::optional<unsigned int> countingSince; // the minutes until the next one
            std::optional<Clock::time_point> savedAt;  // while the message is on the screen
        };
        State gState;

        // The player is in the world and moves freely.
        bool IsPlaying()
        {
            const CPlayerPed* player = FindPlayerPed();
            return player && player->m_fHealth > 0.0f && CWorld::Players[0].m_nPlayerState == PLAYERSTATE_PLAYING &&
                   !FrontEndMenuManager.m_bMenuActive && !loading::IsActive() && !CCutsceneMgr::ms_running &&
                   !TheCamera.m_bWideScreenOn && !TheCamera.GetFading() && TheCamera.GetScreenFadeStatus() == 0 &&
                   !CPad::GetPad(0)->DisablePlayerControls;
        }

        // On foot in the street, with no police, no mission and no war. A game that is loaded goes on from there.
        bool IsQuiet()
        {
            const CPlayerPed* player = FindPlayerPed();
            const CWanted* wanted = FindPlayerWanted();
            return player && !player->bInVehicle && player->bIsStanding && CGame::currArea == 0 && wanted &&
                   wanted->m_nWantedLevel == 0 && !CTheScripts::IsPlayerOnAMission() &&
                   !CTheScripts::bMiniGameInProgress && !CGangWars::GangWarGoingOn();
        }

        // True if one more mission is behind the player since the last frame.
        bool HasPassedMission()
        {
            const int now = static_cast<int>(CStats::GetStatValue(kMissionsPassed));
            const int before = gState.missions.value_or(now);
            gState.missions = now;
            constexpr int kAtOnce = 2; // a bigger jump comes from a mod that skips missions
            return now > before && now - before <= kAtOnce;
        }

        void Update()
        {
            if (!game_start::CanAutosave() || multiplayer::IsActive() || panorama::HoldsGame() ||
                FrontEndMenuManager.m_bGameNotLoaded || !IsPlaying())
            {
                gState.quietSince.reset();
                return;
            }
            const bool passed = HasPassedMission();
            if (mod_settings::Autosave() == mod_settings::Autosaves::Off)
            {
                gState.wanted = false;
                gState.countingSince.reset();
                return;
            }

            const unsigned int now = CTimer::m_snTimeInMilliseconds;
            if (!gState.countingSince || now < *gState.countingSince)
            {
                gState.countingSince = now;
            }
            const unsigned int minutes = static_cast<unsigned int>(mod_settings::AutosaveMinutes());
            if (passed || (minutes > 0 && now - *gState.countingSince >= minutes * 60'000u))
            {
                gState.wanted = true;
            }

            if (!gState.wanted || !IsQuiet())
            {
                gState.quietSince.reset();
                return;
            }
            if (!gState.quietSince || now < *gState.quietSince)
            {
                gState.quietSince = now;
            }
            if (now - *gState.quietSince < kQuietMs)
            {
                return;
            }
            gState.wanted = false;
            gState.quietSince.reset();
            gState.countingSince = now;
            // After a failure there is nothing the player could do in the middle of the game. The log has it.
            if (game_start::Autosave())
            {
                gState.savedAt = Clock::now();
            }
        }

        void DrawMessage()
        {
            if (!gState.savedAt || FrontEndMenuManager.m_bMenuActive)
            {
                return;
            }
            const float shown = std::chrono::duration<float, std::milli>(Clock::now() - *gState.savedAt).count();
            if (shown >= kShownMs)
            {
                gState.savedAt.reset();
                return;
            }
            const float opacity = std::clamp(std::min(shown, kShownMs - shown) / kFadeMs, 0.0f, 1.0f);
            const render::Canvas canvas(SCREEN_WIDTH, SCREEN_HEIGHT);
            render::Painter painter(canvas);
            const float width = widgets::SavedWidth(painter);
            const render::Vec2 topLeft{canvas.Width() - widgets::kMargin - width,
                                       canvas.Height() - widgets::kMargin * 2.0f};
            widgets::DrawSaved(painter, topLeft, opacity, true);
        }
    }

    void Install()
    {
        game_loop::AfterFrame("saving the game by itself", &Update);
        plugin::Events::drawingEvent += [] { Guarded("telling that the game was saved", &DrawMessage); };
        // Another game begins, or a save is loaded: its missions are no news.
        plugin::Events::reInitGameEvent.before += [] { gState = {}; };
        plugin::Events::reInitGameEvent.after += [] { gState = {}; };
    }
}
