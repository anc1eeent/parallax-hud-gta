#include "games/sa/hud/Hud.h"

#include <plugin.h>
#include <CCamera.h>
#include <CEntryExitManager.h>
#include <CHud.h>
#include <CMenuManager.h>
#include <CTheScripts.h>
#include <CTimer.h>
#include <extensions/Screen.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <optional>
#include <string>

#include "core/Guard.h"
#include "core/Input.h"
#include "core/Log.h"
#include "core/Presence.h"
#include "core/render/Canvas.h"
#include "core/render/Color.h"
#include "core/render/Painter.h"
#include "games/sa/Fonts.h"
#include "games/sa/hud/HudMeter.h"
#include "games/sa/hud/HudValues.h"
#include "games/sa/hud/HudView.h"
#include "games/sa/hud/Minimap.h"
#include "games/sa/hud/WeaponIcons.h"
#include "games/sa/map/GameInfo.h"

namespace parallax::sa::hud
{
    namespace
    {
        using Clock = std::chrono::steady_clock;
        using Function = void(__cdecl*)();

        // The places in the game that draw the parts of the stock HUD. The game has already checked there that the HUD is on
        // and that no replay, cutscene or photo hides it.
        constexpr std::uintptr_t kPlayerInfoCall = 0x58FBD6;
        constexpr std::uintptr_t kWantedCall = 0x58FBDB;
        constexpr std::uintptr_t kVehicleNameCall = 0x58FBE9;
        constexpr std::uintptr_t kVitalStatsCall = 0x58FC45;
        constexpr std::uintptr_t kRadarCall = 0x58FC53;
        constexpr std::uintptr_t kAreaNameCall = 0x58D542;

        enum class Mode
        {
            Dynamic,
            Always,
            Stock,
        };

        // How long a part stays after its reason.
        constexpr float kStartSeconds = 8.0f; // everything, after loading and after a pause
        constexpr float kValueSeconds = 5.0f;
        constexpr float kWeaponSeconds = 3.0f;
        constexpr float kToastSeconds = 2.5f;

        constexpr float kLowHealth = 0.25f;

        struct State
        {
            // What the game called before, which can be a function of another mod.
            Function playerInfo = nullptr;
            Function wanted = nullptr;
            Function vehicleName = nullptr;
            Function vitalStats = nullptr;
            Function radar = nullptr;
            Function areaName = nullptr;

            Mode mode = Mode::Dynamic;
            Clock::time_point drawnAt;
            unsigned int frame = 0; // of the values
            std::optional<Values> values;
            float seconds = 0.0f; // since the last frame
            float parts = 0.0f;   // seconds that this frame has taken so far

            Presence start; // everything, after loading
            Presence health;
            Presence armor;
            Presence stamina;
            Presence breath;
            Presence stars;
            Presence weapon;
            Presence money;
            Presence toast;
            Watched<int> healthWatch;
            Watched<int> armorWatch;
            Watched<long long> moneyWatch;
            Watched<int> weaponWatch;
            Watched<int> starsWatch;
        };

        // A function-local static, constructed on first use (see Log.cpp for why).
        State& Current()
        {
            static State state;
            return state;
        }

        float SecondsBetween(Clock::time_point from, Clock::time_point to)
        {
            return std::chrono::duration<float>(to - from).count();
        }

        const char* NameOf(Mode mode)
        {
            switch (mode)
            {
            case Mode::Dynamic:
                return "dynamic HUD";
            case Mode::Always:
                return "full HUD";
            default:
                return "stock HUD";
            }
        }

        // Reads the game once per frame, whichever part comes first. False if there is no player.
        bool BeginFrame(State& state)
        {
            const unsigned int frame = CTimer::m_FrameCounter;
            if (state.values && state.frame == frame)
            {
                return true;
            }
            state.frame = frame;
            state.parts = 0.0f;
            state.values = Read();
            const Clock::time_point now = Clock::now();
            state.seconds = SecondsBetween(state.drawnAt, now);
            state.drawnAt = now;

            constexpr float kPause = 3.0f; // a loaded game, a cutscene or the menu
            if (state.seconds > kPause)
            {
                state.start.Show(kStartSeconds);
                state.moneyWatch.Forget();
                state.healthWatch.Forget();
                state.armorWatch.Forget();
                state.weaponWatch.Forget();
                state.starsWatch.Forget();
            }
            return state.values.has_value();
        }

        void DecideWhatIsShown(State& state)
        {
            const Values& values = *state.values;
            const float seconds = std::min(state.seconds, 0.1f);
            state.start.Update(seconds, false);
            const bool all = values.asked || state.mode == Mode::Always || state.start.IsHeld();
            const bool wanted = values.stars > 0;

            // The health is a share of the most that is possible, so a percent is the smallest change that counts.
            if (state.healthWatch.Changed(static_cast<int>(values.health * 100.0f)))
            {
                state.health.Show(kValueSeconds);
            }
            if (state.armorWatch.Changed(static_cast<int>(values.armor * 100.0f)))
            {
                state.armor.Show(kValueSeconds);
                state.health.Show(kValueSeconds);
            }
            if (state.moneyWatch.Changed(values.money))
            {
                state.money.Show(kValueSeconds);
            }
            if (state.weaponWatch.Changed(values.weapon) || values.fights)
            {
                state.weapon.Show(kWeaponSeconds);
            }
            if (state.starsWatch.Changed(values.stars))
            {
                state.stars.Show(kValueSeconds);
            }

            const bool danger = values.fights || wanted || values.health < 0.4f;
            state.health.Update(seconds, all || danger);
            state.armor.Update(seconds, values.armor > 0.0f && (all || danger));
            state.stamina.Update(seconds, values.stamina < 0.97f);
            state.breath.Update(seconds, values.breath < 0.995f);
            state.stars.Update(seconds, wanted || values.lostStars > 0);
            state.weapon.Update(seconds, all);
            state.money.Update(seconds, all);
        }

        // Every quarter of a second, while the player should notice something.
        bool Flash()
        {
            return CTimer::m_snTimeInMilliseconds / 250 % 2 == 0;
        }

        void DrawToast(render::Painter& painter, State& state)
        {
            state.toast.Update(std::min(state.seconds, 0.1f), false);
            const float opacity = state.toast.Opacity();
            if (opacity <= 0.0f)
            {
                return;
            }
            const render::Rect box = painter.GetCanvas().Place(render::Anchor::Top, {0.0f, 60.0f}, {380.0f, 48.0f});
            painter.FillRoundedRect(box, 6.0f, kGlass.WithAlpha(219).Faded(opacity));
            painter.DrawStringInRect(box, NameOf(state.mode),
                                     {fonts::TextMedium(), 22.5f, render::colors::kWhite.Faded(opacity), 0.0f});
        }

        void DrawParts(State& state)
        {
            const Values& values = *state.values;
            const render::Canvas canvas(SCREEN_WIDTH, SCREEN_HEIGHT);
            render::Painter painter(canvas);
            if (state.mode != Mode::Stock)
            {
                DecideWhatIsShown(state);
                View view;
                view.bars = {
                    {BarKind::Health, values.health, state.health.Opacity(), values.health < kLowHealth && Flash()},
                    {BarKind::Armor, values.armor, state.armor.Opacity()},
                    {BarKind::Stamina, values.stamina, state.stamina.Opacity()},
                    {BarKind::Breath, values.breath, state.breath.Opacity(), values.breath < kLowHealth && Flash()},
                };
                if (values.helpShown)
                {
                    // Down to the map, because the box with the help is at the top. The place comes from the frame before.
                    view.barsBottom = minimap::Top(canvas) - 9.0f;
                }
                const bool lost = values.stars == 0 && values.lostStars > 0;
                view.stars = lost ? values.lostStars : values.stars;
                view.starsFlash = (lost || values.starsNew) && Flash();
                view.starsOpacity = state.stars.Opacity();
                view.values = &values;
                view.weaponOpacity = state.weapon.Opacity();
                view.money = game_info::Dollars(values.money);
                view.moneyOpacity = state.money.Opacity();
                view.time = game_info::Time();
                view.timeOpacity = CHud::bDrawClock ? state.money.Opacity() : 0.0f;
                Draw(painter, view);
            }
            DrawToast(painter, state);
            hud_meter::DrawPanel(painter);
        }

        // --- In the places of the stock HUD -------------------------------------------------------------

        // The player always has a HUD: after an error the stock one comes back. The guard has written it into the log.
        void GiveUp(State& state)
        {
            log::Warning("HUD: the stock one comes back after an error (F5 tries again)");
            state.mode = Mode::Stock;
        }

        bool IsReady(State& state)
        {
            bool ready = false;
            if (!Guarded("reading the values of the HUD", [&] { ready = BeginFrame(state); }))
            {
                state.values.reset();
            }
            return ready;
        }

        void __cdecl DrawPlayerInfo()
        {
            State& state = Current();
            if (!IsReady(state))
            {
                state.playerInfo();
                return;
            }
            const Clock::time_point begin = Clock::now();
            if (state.mode == Mode::Stock)
            {
                state.playerInfo();
            }
            if (!Guarded("drawing the HUD", [&] { DrawParts(state); }))
            {
                GiveUp(state);
            }
            state.parts += SecondsBetween(begin, Clock::now());
        }

        void __cdecl DrawWanted()
        {
            State& state = Current();
            if (state.mode == Mode::Stock || !state.values)
            {
                state.wanted();
            }
        }

        // The small map shows both names itself.
        void __cdecl DrawVehicleName()
        {
            State& state = Current();
            if (state.mode == Mode::Stock || !minimap::IsShown())
            {
                state.vehicleName();
            }
        }

        void __cdecl DrawAreaName()
        {
            State& state = Current();
            if (state.mode == Mode::Stock || !minimap::IsShown())
            {
                state.areaName();
            }
        }

        // What the stock radar checks itself.
        bool IsRadarHidden()
        {
            constexpr int kOff = 2; // the radar mode in the settings
            const int door = CEntryExitManager::ms_exitEnterState;
            const bool flashes = CHud::m_ItemToFlash == ITEM_RADAR && (CTimer::m_FrameCounter & 8) != 0;
            return door == 1 || door == 2 || FrontEndMenuManager.m_nPrefsRadarMode == kOff || flashes;
        }

        void __cdecl DrawRadar()
        {
            State& state = Current();
            const bool ready = IsReady(state);
            // A few interiors are places of their own, far from anything on the map.
            const bool own = ready && state.mode != Mode::Stock && !IsRadarHidden() && !CTheScripts::bPlayerIsOffTheMap;
            bool drawn = false;
            if (own && !Guarded("drawing the minimap",
                                [&] { drawn = minimap::Draw(*state.values, std::min(state.seconds, 0.1f)); }))
            {
                GiveUp(state);
            }
            if (!drawn)
            {
                minimap::Hide();
                const Clock::time_point begin = Clock::now();
                state.radar();
                state.parts += SecondsBetween(begin, Clock::now());
            }
            if (ready)
            {
                Guarded("measuring the HUD",
                        [&] { hud_meter::CountFrame(NameOf(state.mode), *state.values, state.seconds, state.parts); });
            }
        }

        // While the player holds Tab, the game draws a panel with the stats in the place of the radar. Our HUD shows all of
        // its parts then, and the map stays. The stats are a page of the pause menu.
        void __cdecl DrawVitalStats()
        {
            State& state = Current();
            if (state.mode == Mode::Stock || !state.radar || !IsReady(state))
            {
                minimap::Hide();
                state.vitalStats();
                return;
            }
            if (!CHud::bScriptDontDisplayRadar)
            {
                DrawRadar();
            }
        }

        void Replace(std::uintptr_t call, Function& before, Function replacement)
        {
            before = plugin::patch::TranslateCallOffset<Function>(call);
            if (!before)
            {
                log::Warning("HUD: another mod has removed the call at {:#x}, so that part stays as it is", call);
                return;
            }
            plugin::patch::RedirectCall(call, reinterpret_cast<void*>(replacement));
        }

        void HandleKeys()
        {
            State& state = Current();
            if (FrontEndMenuManager.m_bMenuActive)
            {
                return;
            }
            // Not F1 to F3: the game itself uses them for its replays.
            if (!input::Pressed(VK_F5))
            {
                return;
            }
            if (input::IsDown(VK_SHIFT))
            {
                hud_meter::TogglePanel();
            }
            else
            {
                state.mode = state.mode == Mode::Dynamic  ? Mode::Always
                             : state.mode == Mode::Always ? Mode::Stock
                                                          : Mode::Dynamic;
                state.toast.Show(kToastSeconds);
                log::Info("HUD: {}", NameOf(state.mode));
            }
        }
    }

    void Install()
    {
        State& state = Current();
        minimap::Install();
        weapon_icons::Install();
        Replace(kPlayerInfoCall, state.playerInfo, DrawPlayerInfo);
        Replace(kWantedCall, state.wanted, DrawWanted);
        Replace(kVehicleNameCall, state.vehicleName, DrawVehicleName);
        Replace(kVitalStatsCall, state.vitalStats, DrawVitalStats);
        Replace(kRadarCall, state.radar, DrawRadar);
        Replace(kAreaNameCall, state.areaName, DrawAreaName);
        plugin::Events::gameProcessEvent.after += [] { Guarded("reading the keys of the HUD", &HandleKeys); };
    }
}
