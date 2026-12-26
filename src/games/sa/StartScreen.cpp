#include "games/sa/StartScreen.h"

#include <plugin.h>
#include <CCamera.h>
#include <CMenuManager.h>
#include <extensions/Screen.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <optional>
#include <span>

#include "core/Input.h"
#include "core/Log.h"
#include "core/render/Canvas.h"
#include "core/render/Color.h"
#include "core/render/Painter.h"
#include "games/sa/GameStart.h"
#include "games/sa/LoadScreen.h"
#include "games/sa/Localization.h"
#include "games/sa/Panorama.h"
#include "games/sa/SettingsScreen.h"
#include "games/sa/StartupLoad.h"
#include "games/sa/Widgets.h"
#include "games/sa/map/MapBaking.h"

namespace parallax::sa::start_screen
{
    namespace
    {
        using Clock = std::chrono::steady_clock;
        using render::Canvas;
        using render::Color;
        using render::Painter;
        using widgets::kMargin;
        using localization::Text;
        using localization::Tr;
        using widgets::Prompt;

        constexpr float kFlightMs = 2500.0f;
        constexpr float kLogoHeight = 134.56f; // its two lines are then 40 and 120 units large

        // A new row of prompts fades in over this time, so the swap isn't abrupt.
        constexpr float kRowFadeInMs = 200.0f;
        // Before a new world loads, the panorama and the screen fade to black over this time.
        constexpr float kLeaveFadeSeconds = 0.6f;
        constexpr short kFadeToBlack = 0; // CCamera::Fade direction
        constexpr short kFadeToPicture = 1;

        constexpr Color kShade = render::colors::kBlack;

        enum class Screen
        {
            Main,
            Story,
            Load,
            QuitConfirm,
        };

        // What happens once the screen has faded out.
        enum class Exit
        {
            None,
            LoadSave,
            NewGame,
        };

        Screen gScreen = Screen::Main;
        Clock::time_point gScreenShownAt;
        Exit gExit = Exit::None;
        int gExitSlot = 0; // the save to load after the fade
        bool gExitDone = false;
        Clock::time_point gExitStartedAt;
        bool gSettingsWereOpen = false;

        float MillisecondsSince(Clock::time_point time)
        {
            return std::chrono::duration<float, std::milli>(Clock::now() - time).count();
        }

        bool HasSave()
        {
            return startup::MostRecentSaveSlot().has_value();
        }

        // --- Elements ---------------------------------------------------------------------------

        // Soft dark bands at the top and bottom keep the text readable over any part of the world.
        void DrawShade(Painter& painter, float opacity)
        {
            const Canvas& canvas = painter.GetCanvas();
            const Color top = kShade.WithAlpha(130).Faded(opacity);
            const Color bottom = kShade.WithAlpha(150).Faded(opacity);
            painter.FillVerticalGradient({0.0f, 0.0f, canvas.Width(), 340.0f}, top, top.WithAlpha(0));
            painter.FillVerticalGradient({0.0f, canvas.Height() - 280.0f, canvas.Width(), canvas.Height()},
                                         bottom.WithAlpha(0), bottom);
        }

        void DrawLogo(Painter& painter, float opacity)
        {
            widgets::DrawLogo(painter, {kMargin, kMargin}, kLogoHeight, opacity);
        }

        // The prompts of the current screen.
        std::span<const Prompt> CurrentPrompts()
        {
            static constexpr Text kStory{"STORY", "HISTOIRE", "STORY", "STORIA", "HISTORIA"};
            static constexpr Text kSettings{"SETTINGS", "PARAMÈTRES", "EINSTELLUNGEN", "IMPOSTAZIONI", "AJUSTES"};
            static constexpr Text kQuitGame{"QUIT GAME", "QUITTER LE JEU", "SPIEL BEENDEN", "ESCI DAL GIOCO",
                                            "SALIR DEL JUEGO"};
            static constexpr Text kContinue{"CONTINUE", "CONTINUER", "FORTSETZEN", "CONTINUA", "CONTINUAR"};
            static constexpr Text kLoadGame{"LOAD GAME", "CHARGER UNE PARTIE", "SPIEL LADEN", "CARICA PARTITA",
                                            "CARGAR PARTIDA"};
            static constexpr Text kNewGame{"NEW GAME", "NOUVELLE PARTIE", "NEUES SPIEL", "NUOVA PARTITA",
                                           "NUEVA PARTIDA"};
            static constexpr Text kBack{"BACK", "RETOUR", "ZURÜCK", "INDIETRO", "ATRÁS"};
            static constexpr Text kQuitQuestion{"QUIT TO DESKTOP?", "QUITTER VERS LE BUREAU\u00A0?",
                                                "ZUM DESKTOP BEENDEN?", "USCIRE AL DESKTOP?",
                                                "¿SALIR AL ESCRITORIO?"};
            static constexpr Text kYes{"YES", "OUI", "JA", "SÌ", "SÍ"};
            static constexpr Text kNo{"NO", "NON", "NEIN", "NO", "NO"};

            static constexpr std::array<Prompt, 3> kMain{{
                {kSettings, "Z"},
                {kStory, "ENTER"},
                {kQuitGame, "BACKSPACE"},
            }};
            static constexpr std::array<Prompt, 4> kStoryScreen{{
                {kContinue, "ENTER"},
                {kLoadGame, "L"},
                {kNewGame, "N"},
                {kBack, "BACKSPACE"},
            }};
            // Without a save there is nothing to continue or load, so Enter starts a new game.
            static constexpr std::array<Prompt, 2> kStoryWithoutSave{{
                {kNewGame, "ENTER"},
                {kBack, "BACKSPACE"},
            }};
            static constexpr std::array<Prompt, 3> kQuitConfirm{{
                {kQuitQuestion},
                {kYes, "ENTER"},
                {kNo, "BACKSPACE"},
            }};

            switch (gScreen)
            {
            case Screen::Main:
                return kMain;
            case Screen::Story:
                if (HasSave())
                {
                    return kStoryScreen;
                }
                return kStoryWithoutSave;
            case Screen::Load: // draws its own
                return {};
            case Screen::QuitConfirm:
                return kQuitConfirm;
            }
            return kMain;
        }

        void Draw()
        {
            if (!panorama::IsActive())
            {
                return;
            }
            // The settings screen covers the whole screen while it is open. Back from it, the prompts
            // fade in again, as on any screen change.
            if (settings_screen::IsOpen())
            {
                gSettingsWereOpen = true;
                return;
            }
            if (gSettingsWereOpen)
            {
                gSettingsWereOpen = false;
                gScreenShownAt = Clock::now();
            }

            // Everything fades out together while the screen is leaving for a new world.
            const float opacity =
                gExit == Exit::None ? 1.0f : 1.0f - MillisecondsSince(gExitStartedAt) / (kLeaveFadeSeconds * 1000.0f);
            if (opacity <= 0.0f)
            {
                return;
            }
            const float rowOpacity = opacity * std::min(1.0f, MillisecondsSince(gScreenShownAt) / kRowFadeInMs);

            const Canvas canvas(SCREEN_WIDTH, SCREEN_HEIGHT);
            Painter painter(canvas);

            if (gScreen == Screen::Load)
            {
                // Covers the whole screen, the panorama too, so it goes dark instead of transparent.
                load_screen::Draw(painter, std::min(1.0f, MillisecondsSince(gScreenShownAt) / kRowFadeInMs));
                painter.FillRect({0.0f, 0.0f, canvas.Width(), canvas.Height()}, kShade.Faded(1.0f - opacity));
                return;
            }

            DrawShade(painter, opacity);
            DrawLogo(painter, opacity);
            widgets::DrawPrompts(painter, CurrentPrompts(), rowOpacity);
            if (const std::optional<float> share = map_baking::Progress())
            {
                constexpr float kWidth = 380.0f;
                widgets::DrawProgress(painter, {kMargin, canvas.Height() - kMargin}, kWidth, map_baking::kLabel, *share, opacity);
            }
        }

        // --- Actions ----------------------------------------------------------------------------

        void OpenScreen(Screen screen)
        {
            const Screen previous = gScreen;
            gScreen = screen;
            gScreenShownAt = Clock::now();

            // The camera moves between the main and the Story views. The quit question stays on the main one. Behind
            // the Load Game screen the panorama may have moved to another town, on its main view; back from there
            // it flies to that town's Story view.
            if (screen == Screen::Story)
            {
                panorama::FlyTo(panorama::View::Story, kFlightMs);
            }
            else if (screen == Screen::Main && previous == Screen::Story)
            {
                panorama::FlyTo(panorama::View::Main, kFlightMs);
            }
        }

        // Fades the panorama to black; the new world starts loading once the fade has finished.
        void Leave(Exit exit, int slot = 0)
        {
            gExit = exit;
            gExitSlot = slot;
            gExitDone = false;
            gExitStartedAt = Clock::now();
            TheCamera.Fade(kLeaveFadeSeconds, kFadeToBlack);
        }

        // Runs once the fade-out has finished.
        void FinishLeaving()
        {
            const Exit exit = gExit;
            if (exit == Exit::LoadSave)
            {
                if (game_start::LoadSave(gExitSlot))
                {
                    return;
                }
                // The save is gone or damaged: come back and show which one.
                log::Warning("Loading failed: back to the start screen");
                load_screen::MarkDamaged(gExitSlot);
                gExit = Exit::None;
                TheCamera.Fade(kLeaveFadeSeconds, kFadeToPicture);
                OpenScreen(Screen::Load);
                return;
            }
            if (exit == Exit::NewGame)
            {
                game_start::StartNewGame();
            }
        }

        void HandleInput()
        {
            // A stock menu page on screen gets the keys, not us; so does our settings screen.
            if (!panorama::IsActive() || FrontEndMenuManager.m_bMenuActive || settings_screen::IsOpen())
            {
                return;
            }

            // The keyboard is read directly (core/Input); the game's own input is off for the hidden player.
            const bool enter = input::Pressed(VK_RETURN);
            // Esc works as Back too; over the panorama it never opens the pause menu (see PauseMenu.cpp).
            const bool back = input::Pressed(VK_BACK) || input::Pressed(VK_ESCAPE);
            const bool settings = input::Pressed('Z');
            const bool load = input::Pressed('L');
            const bool newGame = input::Pressed('N');

            if (gExit != Exit::None)
            {
                // Leaving: input is ignored until the fade has finished and the new world takes over.
                if (!gExitDone && MillisecondsSince(gExitStartedAt) >= kLeaveFadeSeconds * 1000.0f)
                {
                    gExitDone = true;
                    FinishLeaving();
                }
                return;
            }

            switch (gScreen)
            {
            case Screen::Main:
                if (enter)
                {
                    OpenScreen(Screen::Story);
                }
                else if (settings)
                {
                    settings_screen::Open(settings_screen::Host::StartScreen);
                }
                else if (back)
                {
                    OpenScreen(Screen::QuitConfirm);
                }
                break;

            case Screen::Story:
                if (enter)
                {
                    if (const std::optional<int> slot = startup::MostRecentSaveSlot())
                    {
                        Leave(Exit::LoadSave, *slot);
                    }
                    else
                    {
                        Leave(Exit::NewGame);
                    }
                }
                else if (newGame && HasSave())
                {
                    Leave(Exit::NewGame);
                }
                else if (load && HasSave())
                {
                    load_screen::Open(load_screen::Host::StartScreen);
                    OpenScreen(Screen::Load);
                }
                else if (back)
                {
                    OpenScreen(Screen::Main);
                }
                break;

            case Screen::Load:
                if (const std::optional<load_screen::Action> action =
                        load_screen::HandleInput({.up = input::PressedOrRepeated(VK_UP),
                                                  .down = input::PressedOrRepeated(VK_DOWN),
                                                  .accept = enter,
                                                  .remove = input::Pressed(VK_DELETE),
                                                  .back = back}))
                {
                    if (action->kind == load_screen::Action::Kind::Load)
                    {
                        Leave(Exit::LoadSave, action->slot);
                    }
                    else
                    {
                        OpenScreen(Screen::Story);
                    }
                }
                break;

            case Screen::QuitConfirm:
                if (enter)
                {
                    game_start::QuitToDesktop();
                }
                else if (back)
                {
                    OpenScreen(Screen::Main);
                }
                break;
            }
        }
    }

    void Install()
    {
        plugin::Events::drawingEvent += [] { Draw(); };
        plugin::Events::gameProcessEvent += [] { HandleInput(); };
    }
}
