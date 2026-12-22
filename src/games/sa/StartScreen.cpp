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
#include "core/render/Font.h"
#include "core/render/Painter.h"
#include "games/sa/Fonts.h"
#include "games/sa/GameStart.h"
#include "games/sa/Localization.h"
#include "games/sa/Panorama.h"
#include "games/sa/SettingsScreen.h"
#include "games/sa/StartupLoad.h"
#include "games/sa/Widgets.h"

namespace parallax::sa::start_screen
{
    namespace
    {
        using Clock = std::chrono::steady_clock;
        using render::Canvas;
        using render::Color;
        using render::Painter;
        using render::Rect;
        using render::TextAlign;
        using render::TextStyle;
        using widgets::kKeyHeight;
        using widgets::kMargin;
        using localization::Text;
        using localization::Tr;
        using widgets::Prompt;

        constexpr float kFlightMs = 2500.0f;

        // A new row of prompts fades in over this time, so the swap isn't abrupt.
        constexpr float kRowFadeInMs = 200.0f;
        // Before a new world loads, the panorama and the screen fade to black over this time.
        constexpr float kLeaveFadeSeconds = 0.6f;
        constexpr short kFadeToBlack = 0; // CCamera::Fade direction
        constexpr short kFadeToPicture = 1;

        constexpr Color kWhite = render::colors::kWhite;
        constexpr Color kDimmed = kWhite.WithAlpha(140);
        constexpr Color kShade = render::colors::kBlack;

        enum class Screen
        {
            Main,
            Story,
            QuitConfirm,
        };

        enum class Tab
        {
            Story,
            Extras,
        };

        // What happens once the screen has faded out.
        enum class Exit
        {
            None,
            Continue,
            NewGame,
        };

        Screen gScreen = Screen::Main;
        Tab gTab = Tab::Story;
        Clock::time_point gScreenShownAt;
        Exit gExit = Exit::None;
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

        // --- Text styles ------------------------------------------------------------------------

        TextStyle TabStyle(bool active, float opacity)
        {
            return {fonts::Heading(), 36.0f, (active ? kWhite : kDimmed).Faded(opacity), 0.04f};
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
            // Placeholder until the real SA logo artwork.
            painter.DrawString({kMargin, kMargin}, "GRAND THEFT AUTO",
                               {fonts::Heading(), 40.0f, kWhite.Faded(opacity), 0.12f});
            painter.DrawString({kMargin, kMargin + 52.0f}, "SAN ANDREAS",
                               {fonts::HeadingBold(), 120.0f, kWhite.Faded(opacity), 0.02f});
        }

        // One tab label, right-aligned at `right`, underlined when active. Returns its width.
        float DrawTab(Painter& painter, float right, float centerY, const Text& text, bool active, float opacity)
        {
            const TextStyle style = TabStyle(active, opacity);
            const std::string_view label = Tr(text);
            const float width = painter.MeasureString(label, style);
            const Rect box{right - width, centerY - 24.0f, right, centerY + 24.0f};
            painter.DrawStringInRect(box, label, style, TextAlign::Right);
            if (active)
            {
                painter.FillRect({box.left, box.bottom + 8.0f, box.right, box.bottom + 12.0f}, kWhite.Faded(opacity));
            }
            return width;
        }

        constexpr Text kStory{"STORY", "HISTOIRE", "STORY", "STORIA", "HISTORIA"};
        constexpr Text kExtras{"EXTRAS", "BONUS", "EXTRAS", "EXTRA", "EXTRAS"};

        void DrawTabs(Painter& painter, float opacity)
        {
            // Left to right: [Q] STORY  EXTRAS [E]
            const float centerY = kMargin + kKeyHeight * 0.5f;
            float right = painter.GetCanvas().Width() - kMargin;

            right -= widgets::DrawKey(painter, right, centerY, "E", opacity) + 18.0f;
            right -= DrawTab(painter, right, centerY, kExtras, gTab == Tab::Extras, opacity) + 36.0f;
            right -= DrawTab(painter, right, centerY, kStory, gTab == Tab::Story, opacity) + 18.0f;
            widgets::DrawKey(painter, right, centerY, "Q", opacity);
        }

        // The prompts of the current screen.
        std::span<const Prompt> CurrentPrompts()
        {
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
            // Without a save there is nothing to continue, so Enter starts a new game.
            static constexpr std::array<Prompt, 3> kStoryWithoutSave{{
                {kNewGame, "ENTER"},
                {kLoadGame, "L"},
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

            DrawShade(painter, opacity);
            DrawLogo(painter, opacity);
            DrawTabs(painter, opacity);
            widgets::DrawPrompts(painter, CurrentPrompts(), rowOpacity);
        }

        // --- Actions ----------------------------------------------------------------------------

        void OpenScreen(Screen screen)
        {
            const Screen previous = gScreen;
            gScreen = screen;
            gScreenShownAt = Clock::now();

            // The camera moves between the main and the Story views; the quit question stays on the main view.
            if (screen == Screen::Story && previous == Screen::Main)
            {
                panorama::FlyTo(panorama::View::Story, kFlightMs);
            }
            else if (screen == Screen::Main && previous == Screen::Story)
            {
                panorama::FlyTo(panorama::View::Main, kFlightMs);
            }
        }

        // Fades the panorama to black; the new world starts loading once the fade has finished.
        void Leave(Exit exit)
        {
            gExit = exit;
            gExitDone = false;
            gExitStartedAt = Clock::now();
            TheCamera.Fade(kLeaveFadeSeconds, kFadeToBlack);
        }

        // Runs once the fade-out has finished.
        void FinishLeaving()
        {
            const Exit exit = gExit;
            if (exit == Exit::Continue)
            {
                const std::optional<int> slot = startup::MostRecentSaveSlot();
                if (slot && game_start::LoadSave(*slot))
                {
                    return;
                }
                // The save is gone or damaged: come back to the start screen.
                log::Warning("Continue failed: back to the start screen");
                gExit = Exit::None;
                TheCamera.Fade(kLeaveFadeSeconds, kFadeToPicture);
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
            // Esc works as Back too; the panorama keeps it from opening the pause menu.
            const bool back = input::Pressed(VK_BACK) || input::Pressed(VK_ESCAPE);
            const bool settings = input::Pressed('Z');
            const bool load = input::Pressed('L');
            const bool newGame = input::Pressed('N');
            const bool previousTab = input::Pressed('Q');
            const bool nextTab = input::Pressed('E');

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

            if (previousTab)
            {
                gTab = Tab::Story;
            }
            if (nextTab)
            {
                gTab = Tab::Extras;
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
                    settings_screen::Open();
                }
                else if (back)
                {
                    OpenScreen(Screen::QuitConfirm);
                }
                break;

            case Screen::Story:
                if (enter)
                {
                    Leave(HasSave() ? Exit::Continue : Exit::NewGame);
                }
                else if (newGame && HasSave())
                {
                    Leave(Exit::NewGame);
                }
                else if (load)
                {
                    log::Info("Start screen: Load Game (not wired yet)");
                }
                else if (back)
                {
                    OpenScreen(Screen::Main);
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
