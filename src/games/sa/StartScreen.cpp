#include "games/sa/StartScreen.h"

#include <plugin.h>
#include <safetyhook.hpp>
#include <CCamera.h>
#include <CMenuManager.h>
#include <RenderWare.h>
#include <extensions/Screen.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <optional>
#include <span>

#include "core/Guard.h"
#include "core/Input.h"
#include "core/Log.h"
#include "core/render/Canvas.h"
#include "core/render/Color.h"
#include "core/render/Painter.h"
#include "games/sa/GameLoop.h"
#include "games/sa/GameStart.h"
#include "games/sa/Hooks.h"
#include "games/sa/LoadScreen.h"
#include "games/sa/Loading.h"
#include "games/sa/Localization.h"
#include "games/sa/ModSettings.h"
#include "games/sa/MenuKeys.h"
#include "games/sa/Panorama.h"
#include "games/sa/ScreenBackground.h"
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
        using gamepad::Button;
        using widgets::Prompt;

        constexpr float kFlightMs = 2500.0f;
        constexpr float kLogoHeight = 134.56f; // its two lines are then 40 and 120 units large

        // A new row of prompts fades in over this time, so the swap isn't abrupt.
        constexpr float kRowFadeInMs = 200.0f;
        // Before a new world loads, the panorama and the screen fade to black over this time.
        constexpr float kLeaveFadeSeconds = 0.6f;
        // The simple menu comes out of the black that the title screen has left.
        constexpr float kArriveFadeMs = 400.0f;
        constexpr short kFadeToBlack = 0; // CCamera::Fade direction
        constexpr short kFadeToPicture = 1;

        constexpr Color kShade = render::colors::kBlack;

        // RwCamera* RsCameraShowRaster(RwCamera*): puts the finished frame on the screen.
        constexpr std::uintptr_t kShowFrame = 0x619440;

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
            ToPanorama, // the start screen comes back, in front of the panorama
        };

        Screen gScreen = Screen::Main;
        Clock::time_point gScreenShownAt;
        Exit gExit = Exit::None;
        int gExitSlot = 0; // the save to load after the fade
        bool gExitDone = false;
        Clock::time_point gExitStartedAt;
        bool gSettingsWereOpen = false;
        bool gPanoramaFailed = false; // it was switched on in the simple menu, but isn't available
        std::optional<Clock::time_point> gArrivedAt; // the first frame
        int gFrames = 0;

        // A function-local static, constructed on first use (see Panorama.cpp for why).
        SafetyHookInline& ShowFrameHook()
        {
            static SafetyHookInline hook;
            return hook;
        }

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
            static constexpr Text kStory{"STORY", "HISTOIRE", "STORY", "STORIA", "HISTORIA", "СЮЖЕТ", "СЮЖЕТ",
                                         "HISTÓRIA", "HİKÂYE"};
            static constexpr Text kSettings{"SETTINGS", "PARAMÈTRES", "EINSTELLUNGEN", "IMPOSTAZIONI", "AJUSTES",
                                            "НАЛАШТУВАННЯ", "НАСТРОЙКИ", "CONFIGURAÇÕES", "AYARLAR"};
            static constexpr Text kQuitGame{"QUIT GAME", "QUITTER LE JEU", "SPIEL BEENDEN", "ESCI DAL GIOCO",
                                            "SALIR DEL JUEGO", "ВИЙТИ З ГРИ", "ВЫЙТИ ИЗ ИГРЫ", "SAIR DO JOGO",
                                            "OYUNDAN ÇIK"};
            static constexpr Text kContinue{"CONTINUE", "CONTINUER", "FORTSETZEN", "CONTINUA", "CONTINUAR",
                                            "ПРОДОВЖИТИ", "ПРОДОЛЖИТЬ", "CONTINUAR", "DEVAM ET"};
            static constexpr Text kLoadGame{"LOAD GAME", "CHARGER UNE PARTIE", "SPIEL LADEN", "CARICA PARTITA",
                                            "CARGAR PARTIDA", "ЗАВАНТАЖИТИ ГРУ", "ЗАГРУЗИТЬ ИГРУ", "CARREGAR JOGO",
                                            "OYUN YÜKLE"};
            static constexpr Text kNewGame{"NEW GAME", "NOUVELLE PARTIE", "NEUES SPIEL", "NUOVA PARTITA",
                                           "NUEVA PARTIDA", "НОВА ГРА", "НОВАЯ ИГРА", "NOVO JOGO", "YENİ OYUN"};
            static constexpr Text kBack{"BACK", "RETOUR", "ZURÜCK", "INDIETRO", "ATRÁS", "НАЗАД", "НАЗАД", "VOLTAR",
                                        "GERİ"};

            static constexpr std::array<Prompt, 3> kMain{{
                {kSettings, "Z", Button::Y},
                {kStory, "ENTER", Button::A},
                {kQuitGame, "BACKSPACE", Button::B},
            }};
            static constexpr std::array<Prompt, 4> kStoryScreen{{
                {kContinue, "ENTER", Button::A},
                {kLoadGame, "L", Button::X},
                {kNewGame, "N", Button::Y},
                {kBack, "BACKSPACE", Button::B},
            }};
            // Without a save there is nothing to continue or load, so Enter starts a new game.
            static constexpr std::array<Prompt, 2> kStoryWithoutSave{{
                {kNewGame, "ENTER", Button::A},
                {kBack, "BACKSPACE", Button::B},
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
            case Screen::QuitConfirm:
                return {};
            }
            return kMain;
        }

        // Covers everything drawn so far with black, for the way into and out of the simple menu. The panorama has the
        // game's own fade.
        void DrawBlack(Painter& painter, float amount)
        {
            const Canvas& canvas = painter.GetCanvas();
            painter.FillRect({0.0f, 0.0f, canvas.Width(), canvas.Height()}, kShade.Faded(std::clamp(amount, 0.0f, 1.0f)));
        }

        void DrawScreen()
        {
            if (!gArrivedAt)
            {
                gArrivedAt = Clock::now();
            }
            ++gFrames;

            const bool isSimple = IsSimple();
            // Switched off while the panorama is there already, it is only covered: the world stays until the game ends.
            const bool isPlain = isSimple || !mod_settings::Panorama();

            // The settings screen covers the whole screen while it is open. Back from it, the prompts
            // fade in again, as on any screen change.
            if (settings_screen::IsOpen())
            {
                gSettingsWereOpen = true;
                if (isSimple) // it fades in, so something has to be behind it
                {
                    const Canvas canvas(SCREEN_WIDTH, SCREEN_HEIGHT);
                    Painter painter(canvas);
                    screen_background::DrawPlain(painter);
                }
                return;
            }
            if (gSettingsWereOpen)
            {
                gSettingsWereOpen = false;
                gScreenShownAt = Clock::now();
            }

            // Everything fades out together while the screen is leaving for a new world.
            const float opacity = std::max(
                0.0f, gExit == Exit::None ? 1.0f : 1.0f - MillisecondsSince(gExitStartedAt) / (kLeaveFadeSeconds * 1000.0f));
            if (opacity == 0.0f && !isSimple)
            {
                return;
            }
            const float rowOpacity = opacity * std::min(1.0f, MillisecondsSince(gScreenShownAt) / kRowFadeInMs);

            const Canvas canvas(SCREEN_WIDTH, SCREEN_HEIGHT);
            Painter painter(canvas);

            if (isPlain)
            {
                screen_background::DrawPlain(painter);
            }
            if (gScreen == Screen::Load)
            {
                // Covers the whole screen, the panorama too, so it goes dark instead of transparent.
                load_screen::Draw(painter, std::min(1.0f, MillisecondsSince(gScreenShownAt) / kRowFadeInMs));
                DrawBlack(painter, 1.0f - opacity);
                return;
            }

            if (!isPlain)
            {
                DrawShade(painter, opacity);
            }
            DrawLogo(painter, opacity);
            if (gScreen == Screen::QuitConfirm)
            {
                static constexpr Text kQuitQuestion{"Quit to Desktop?", "Quitter vers le bureau\u00A0?",
                                                    "Zum Desktop beenden?", "Uscire al desktop?",
                                                    "¿Salir al escritorio?", "Вийти з гри?", "Выйти из игры?",
                                                    "Sair para a área de trabalho?", "Masaüstüne çıkılsın mı?"};
                widgets::DrawQuestion(painter, kQuitQuestion, {}, widgets::YesOrNo(), rowOpacity);
            }
            else
            {
                widgets::DrawPrompts(painter, CurrentPrompts(), rowOpacity);
            }
            if (const std::optional<float> share = map_baking::Progress())
            {
                constexpr float kWidth = 380.0f;
                widgets::DrawProgress(painter, {kMargin, canvas.Height() - kMargin}, kWidth, map_baking::kLabel, *share, opacity);
            }
            if (isPlain)
            {
                DrawBlack(painter, 1.0f - opacity);
            }
            if (isSimple)
            {
                DrawBlack(painter, 1.0f - MillisecondsSince(*gArrivedAt) / kArriveFadeMs);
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

        // Fades the panorama to black behind the loading screen; the new world starts loading once the fade has finished.
        void Leave(Exit exit, int slot = 0)
        {
            const float seconds = MillisecondsSince(gArrivedAt.value_or(Clock::now())) / 1000.0f;
            log::Info("Start screen left after {:.0f} s, {:.0f} frames per second", seconds,
                      static_cast<float>(gFrames) / std::max(seconds, 0.001f));
            switch (exit)
            {
            case Exit::LoadSave:
                loading::ShowSave(slot, loading::Arrival::Soft);
                break;
            case Exit::NewGame:
                loading::ShowNewGame(loading::Arrival::Soft);
                break;
            case Exit::ToPanorama:
                loading::ShowPanorama(loading::Arrival::Soft);
                break;
            case Exit::None:
                break;
            }
            gExit = exit;
            gExitSlot = slot;
            gExitDone = false;
            gExitStartedAt = Clock::now();
            if (!IsSimple()) // nothing runs there that would move the game's fade on
            {
                TheCamera.Fade(kLeaveFadeSeconds, kFadeToBlack);
            }
        }

        // The settings were opened in the simple menu, and the panorama is switched on now.
        bool WantsPanorama()
        {
            return IsSimple() && mod_settings::Panorama() && !gPanoramaFailed;
        }

        // Runs once the fade-out has finished.
        void FinishLeaving()
        {
            const Exit exit = gExit;
            const bool wasSimple = IsSimple();
            if (exit == Exit::LoadSave)
            {
                if (game_start::LoadSave(gExitSlot))
                {
                    if (wasSimple)
                    {
                        startup::HideLoadingScreen();
                    }
                    return;
                }
                // The save is gone or damaged: come back and show which one.
                log::Warning("Loading failed: back to the start screen");
                loading::Cancel();
                load_screen::MarkDamaged(gExitSlot);
                gExit = Exit::None;
                if (!IsSimple())
                {
                    TheCamera.Fade(kLeaveFadeSeconds, kFadeToPicture);
                }
                OpenScreen(Screen::Load);
                return;
            }
            if (exit == Exit::NewGame)
            {
                game_start::StartNewGame();
                if (wasSimple)
                {
                    startup::HideLoadingScreen();
                }
                return;
            }
            if (exit == Exit::ToPanorama)
            {
                // Either way the start screen begins anew: before the panorama, or as the simple menu that it was.
                gExit = Exit::None;
                gArrivedAt.reset();
                gFrames = 0;
                if (startup::SwitchToPanorama())
                {
                    startup::HideLoadingScreen();
                    return;
                }
                log::Warning("The panorama is unavailable: the simple start menu stays");
                loading::Cancel();
                gPanoramaFailed = true;
            }
        }

        void HandleKeys()
        {
            // The keys are read directly (MenuKeys.h); the game's own input is off for the hidden player. Esc means Back
            // here too: over the panorama it never opens the pause menu (see PauseMenu.cpp).
            const bool enter = menu_keys::Accept();
            const bool back = menu_keys::Back();
            const bool settings = input::Pressed('Z') || gamepad::Pressed(Button::Y);
            const bool load = input::Pressed('L') || gamepad::Pressed(Button::X);
            const bool newGame = input::Pressed('N') || gamepad::Pressed(Button::Y);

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
            if (WantsPanorama())
            {
                Leave(Exit::ToPanorama);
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
                        load_screen::HandleInput({.up = menu_keys::Up(),
                                                  .down = menu_keys::Down(),
                                                  .accept = enter,
                                                  .remove = menu_keys::Remove(),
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

        // Other mods have limiters of their own for the menus (see also map/MapScreen.cpp): Windowed Mode 2.0 lets the start
        // menu run at 30 frames per second unless its settings say something else. So while a frame of the simple start
        // menu goes to the screen, the game says that no menu is open.
        RwCamera* __cdecl ShowFrame(RwCamera* camera)
        {
            const bool isHidden = IsSimple() && FrontEndMenuManager.m_bMenuActive;
            if (isHidden)
            {
                FrontEndMenuManager.m_bMenuActive = false;
            }
            RwCamera* result = ShowFrameHook().ccall<RwCamera*>(camera);
            if (isHidden)
            {
                FrontEndMenuManager.m_bMenuActive = true;
            }
            return result;
        }
    }

    void Install()
    {
        plugin::Events::drawingEvent += []
        {
            if (panorama::IsActive())
            {
                Guarded("drawing the start menu", &DrawScreen);
            }
        };
        game_loop::AfterFrame("reading the keys of the start menu", []
        {
            // A stock menu page on screen gets the keys, not us; so does our settings screen.
            if (panorama::IsActive() && !FrontEndMenuManager.m_bMenuActive && !settings_screen::IsOpen())
            {
                HandleKeys();
            }
        });

        if (!hooks::Create(ShowFrameHook(), kShowFrame, reinterpret_cast<void*>(&ShowFrame), "RsCameraShowRaster"))
        {
            log::Warning("Couldn't hook RsCameraShowRaster: other mods may slow the simple start menu down");
        }
    }

    bool IsActive()
    {
        return panorama::IsActive() || IsSimple();
    }

    bool IsSimple()
    {
        return startup::UsesSimpleMenu() && FrontEndMenuManager.m_bGameNotLoaded;
    }

    void Draw()
    {
        DrawScreen();
        settings_screen::Draw();
    }

    void HandleInput()
    {
        // The rest of the mod reads the keys at the start of every frame of a running game. Here none runs.
        menu_keys::Update();
        if (settings_screen::IsOpen())
        {
            settings_screen::HandleInput();
        }
        else
        {
            HandleKeys();
        }
    }
}
