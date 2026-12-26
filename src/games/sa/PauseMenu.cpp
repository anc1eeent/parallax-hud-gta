#include "games/sa/PauseMenu.h"

#include <plugin.h>
#include <safetyhook.hpp>
#include <CAudioEngine.h>
#include <CMenuManager.h>
#include <CPad.h>
#include <CRGBA.h>
#include <CRect.h>
#include <CScene.h>
#include <RenderWare.h>
#include <eAudioEvents.h>
#include <extensions/Screen.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "core/Input.h"
#include "core/Log.h"
#include "core/render/Canvas.h"
#include "core/render/Painter.h"
#include "games/sa/GameStart.h"
#include "games/sa/LoadScreen.h"
#include "games/sa/Localization.h"
#include "games/sa/Panorama.h"
#include "games/sa/PauseBackdrop.h"
#include "games/sa/PauseMenuView.h"
#include "games/sa/SettingsScreen.h"
#include "games/sa/Widgets.h"
#include "games/sa/map/MapScreen.h"

namespace parallax::sa::pause_menu
{
    namespace
    {
        using Clock = std::chrono::steady_clock;
        using icons::Icon;
        using localization::Text;
        using widgets::Prompt;

        // CMenuManager::CheckForMenuClosing runs every frame, in the game and in the menu: it opens and closes
        // the menu.
        constexpr std::uintptr_t kCheckForMenuClosing = 0x576B70;
        // CMenuManager::UserInput: keyboard, mouse and gamepad on the open page.
        constexpr std::uintptr_t kUserInput = 0x57FD70;
        // CMenuManager::DrawBackground draws the whole open page, not only its background.
        constexpr std::uintptr_t kDrawBackground = 0x57B750;
        // DoRWStuffEndOfFrame finishes a frame and shows it.
        constexpr std::uintptr_t kEndOfFrame = 0x53D840;

        // The game's number for "no page yet"; drawing the menu turns it into the pause page. Stock pages go
        // back to it. gta-reversed calls it SCREEN_INITIAL.
        constexpr int kPageInitial = 42;

        constexpr float kOpenMs = 180.0f;
        constexpr float kLoadScreenFadeMs = 150.0f;
        constexpr float kCloseMs = 140.0f;
        // How fast the white bar catches up with the selected item: it covers most of the way in this time.
        constexpr float kHighlightMs = 45.0f;
        // How many frames to wait for the picture behind the menu. The game draws no world while the screen is
        // faded to black, and then the menu opens without one.
        constexpr int kMaxFramesToWait = 3;
        // The game moves the mouse to the center of the screen when the menu opens. That isn't the player
        // reaching for the mouse, so the cursor stays hidden.
        constexpr auto kIgnoreMouseTime = std::chrono::milliseconds(150);

        // --- Items ----------------------------------------------------------------------------------

        enum class Action
        {
            OpenMap,
            OpenGame,
            OpenBrief,
            OpenStats,
            OpenSettings,
            LoadGame,
            NewGame,
            QuitGame,
        };

        struct Item
        {
            RowView view;
            Action action;
            // The same item's place on the stock page. A stock page that closes selects the item it was
            // opened from by this number.
            int stockEntry;
        };

        constexpr std::array<Item, 6> kMainItems{{
            {{{"Map", "Carte", "Karte", "Mappa", "Mapa"}, Icon::Map}, Action::OpenMap, 2},
            {{{"Game", "Partie", "Spiel", "Partita", "Partida"}, Icon::Game}, Action::OpenGame, 1},
            {{{"Brief", "Briefing", "Briefing", "Briefing", "Informe"}, Icon::Brief}, Action::OpenBrief, 4},
            {{{"Stats", "Statistiques", "Statistiken", "Statistiche", "Estadísticas"}, Icon::Stats},
             Action::OpenStats,
             3},
            {{{"Settings", "Paramètres", "Einstellungen", "Impostazioni", "Ajustes"}, Icon::Settings},
             Action::OpenSettings,
             5},
            {{{"Quit Game", "Quitter le jeu", "Spiel beenden", "Esci dal gioco", "Salir del juego"}, Icon::Quit},
             Action::QuitGame,
             6},
        }};

        constexpr Text kGameHeading{"Game", "Partie", "Spiel", "Partita", "Partida"};
        // Saves are deleted on the Load Game screen.
        constexpr std::array<Item, 2> kGameItems{{
            {{{"Load Game", "Charger une partie", "Spiel laden", "Carica partita", "Cargar partida"}, {}},
             Action::LoadGame,
             1},
            {{{"New Game", "Nouvelle partie", "Neues Spiel", "Nuova partita", "Nueva partida"}, {}},
             Action::NewGame,
             0},
        }};

        // --- State ----------------------------------------------------------------------------------

        enum class Page
        {
            Main,
            Game,
        };

        // A question that has to be answered before the game is restarted or closed.
        enum class Question
        {
            None,
            NewGame,
            QuitGame,
        };

        // Why the menu is about to open. It opens a frame later, once the picture behind it has been taken.
        enum class Opening
        {
            None,
            ByEsc,
            ByRequest, // the game asks for it, for example when its window comes back to the front
        };

        struct State
        {
            Page page = Page::Main;
            int row = 0;
            float highlight = 0.0f;
            Question question = Question::None;
            std::optional<Clock::time_point> loadScreenSince; // the Load Game screen covers the menu
            Clock::time_point openedAt;
            std::optional<Clock::time_point> closingAt; // the menu is sliding out; then the game goes on
            Clock::time_point drawnAt;
            int mouseX = 0;
            int mouseY = 0;

            Opening opening = Opening::None;
            int framesWaited = 0;
            // While the game opens its menu, it shows two black frames and loads textures. They stay hidden,
            // so the last frame of the game remains on the screen until the menu is drawn.
            bool hideFrames = false;
        };

        // Ready before any code runs, so it can't be reset after Install() (see Panorama.cpp for how that
        // happens).
        constinit State gState;

        // Hooks are function-local statics, constructed on first use (see Panorama.cpp for why).
        SafetyHookInline& MenuClosingHook()
        {
            static SafetyHookInline hook;
            return hook;
        }

        SafetyHookInline& UserInputHook()
        {
            static SafetyHookInline hook;
            return hook;
        }

        SafetyHookInline& DrawBackgroundHook()
        {
            static SafetyHookInline hook;
            return hook;
        }

        SafetyHookInline& EndOfFrameHook()
        {
            static SafetyHookInline hook;
            return hook;
        }

        // The mod's page that replaces the open stock page, if there is one. The stock start menu uses some of
        // the same pages, but there no game is loaded.
        std::optional<Page> ReplacedPage(const CMenuManager& menu)
        {
            if (menu.m_bGameNotLoaded)
            {
                return std::nullopt;
            }
            switch (menu.m_nCurrentMenuPage)
            {
            case kPageInitial:
            case MENUPAGE_PAUSE_MENU:
                return Page::Main;
            case MENUPAGE_NEW_GAME: // New Game, Load Game, Delete Game
                return Page::Game;
            default:
                return std::nullopt;
            }
        }

        std::span<const Item> Items(Page page)
        {
            if (page == Page::Game)
            {
                return kGameItems;
            }
            return kMainItems;
        }

        int FindRow(Page page, const auto& matches)
        {
            const std::span<const Item> items = Items(page);
            const auto found = std::ranges::find_if(items, matches);
            return found == items.end() ? 0 : static_cast<int>(found - items.begin());
        }

        void ShowPage(Page page, int row)
        {
            gState.page = page;
            gState.row = row;
            gState.highlight = static_cast<float>(row);
            gState.question = Question::None;
        }

        // Follows the game to another page. That happens when a stock page closes, and the game then selects
        // the item the page was opened from.
        void FollowStockPage(const CMenuManager& menu, Page page)
        {
            if (page != gState.page)
            {
                ShowPage(page, FindRow(page, [&](const Item& item) { return item.stockEntry == menu.m_nCurrentMenuEntry; }));
            }
        }

        // --- Actions --------------------------------------------------------------------------------

        void PlaySound(eAudioEvents sound)
        {
            AudioEngine.ReportFrontendAudioEvent(sound, 0.0f, 1.0f);
        }

        float MillisecondsSince(Clock::time_point time)
        {
            return std::chrono::duration<float, std::milli>(Clock::now() - time).count();
        }

        // Starts closing the menu. The game stays paused until the menu has slid out.
        void Resume()
        {
            gState.closingAt = Clock::now();
        }

        // From 0 (closed) to 1 (fully open).
        float Openness()
        {
            if (gState.closingAt)
            {
                return std::max(0.0f, 1.0f - MillisecondsSince(*gState.closingAt) / kCloseMs);
            }
            return std::min(1.0f, MillisecondsSince(gState.openedAt) / kOpenMs);
        }

        void OpenGamePage(CMenuManager& menu)
        {
            menu.SwitchToNewScreen(MENUPAGE_NEW_GAME);
            ShowPage(Page::Game, 0);
        }

        void BackToMainPage(CMenuManager& menu)
        {
            menu.SwitchToNewScreen(MENUPAGE_PAUSE_MENU);
            ShowPage(Page::Main, FindRow(Page::Main, [](const Item& item) { return item.action == Action::OpenGame; }));
        }

        void Activate(CMenuManager& menu, Action action)
        {
            PlaySound(AE_FRONTEND_SELECT);
            switch (action)
            {
            case Action::OpenMap:
                // Without a scene to show there is still the stock map, so the player is never left without one.
                if (!map_screen::Open())
                {
                    menu.SwitchToNewScreen(MENUPAGE_MAP);
                }
                break;
            case Action::OpenGame:
                OpenGamePage(menu);
                break;
            case Action::OpenBrief:
                menu.SwitchToNewScreen(MENUPAGE_BRIEFS);
                break;
            case Action::OpenStats:
                // The number of this page is 0, which the game takes for "where the current page's first item
                // leads". On the pause page that is Stats, so it works out.
                menu.SwitchToNewScreen(MENUPAGE_STATS);
                break;
            case Action::OpenSettings:
                settings_screen::Open(settings_screen::Host::PauseMenu);
                break;
            case Action::LoadGame:
                load_screen::Open(load_screen::Host::PauseMenu);
                gState.loadScreenSince = Clock::now();
                break;
            case Action::NewGame:
                gState.question = Question::NewGame;
                break;
            case Action::QuitGame:
                gState.question = Question::QuitGame;
                break;
            }
        }

        void Answer(bool yes)
        {
            const Question question = gState.question;
            gState.question = Question::None;
            PlaySound(yes ? AE_FRONTEND_SELECT : AE_FRONTEND_BACK);
            if (!yes)
            {
                return;
            }
            if (question == Question::NewGame)
            {
                game_start::StartNewGame();
            }
            else if (question == Question::QuitGame)
            {
                game_start::QuitToDesktop();
            }
        }

        // --- Input ----------------------------------------------------------------------------------

        bool JustOpened()
        {
            return Clock::now() - gState.openedAt < kIgnoreMouseTime;
        }

        bool Pressed(short now, short before)
        {
            return now != 0 && before == 0;
        }

        bool BackPressed()
        {
            const CPad* pad = CPad::GetPad(0);
            return input::Pressed(VK_ESCAPE) || input::Pressed(VK_BACK) ||
                   Pressed(pad->NewState.ButtonTriangle, pad->OldState.ButtonTriangle);
        }

        // Takes the mouse as it is. Another screen covered the menu, and what the mouse did there shouldn't
        // change the selection here.
        void RememberMouse(const CMenuManager& menu)
        {
            gState.mouseX = std::clamp(menu.m_nMouseTempPosX, 0, static_cast<int>(SCREEN_WIDTH));
            gState.mouseY = std::clamp(menu.m_nMouseTempPosY, 0, static_cast<int>(SCREEN_HEIGHT));
        }

        // Reads the mouse, moves the selection to the row it points at, and returns true if it was clicked.
        bool HandleMouse(CMenuManager& menu)
        {
            // The game window reports the mouse here, in pixels; the stock menu reads the same two fields.
            const int x = std::clamp(menu.m_nMouseTempPosX, 0, static_cast<int>(SCREEN_WIDTH));
            const int y = std::clamp(menu.m_nMouseTempPosY, 0, static_cast<int>(SCREEN_HEIGHT));
            const bool moved = x != gState.mouseX || y != gState.mouseY;
            gState.mouseX = x;
            gState.mouseY = y;
            // Keep the stock menu's own copies up to date, for when one of its pages opens.
            menu.m_nMouseOldPosX = menu.m_nMousePosX = x;
            menu.m_nMouseOldPosY = menu.m_nMousePosY = y;
            if (moved && !JustOpened())
            {
                menu.m_bShowMouse = true;
            }
            if (!menu.m_bShowMouse || gState.question != Question::None)
            {
                return false;
            }

            const render::Canvas canvas(SCREEN_WIDTH, SCREEN_HEIGHT);
            const float canvasX = canvas.FromScreen(static_cast<float>(x));
            const float canvasY = canvas.FromScreen(static_cast<float>(y));
            const int count = static_cast<int>(Items(gState.page).size());
            for (int row = 0; row < count; ++row)
            {
                const render::Rect area = RowArea(gState.page != Page::Main, static_cast<float>(row));
                if (canvasX < area.left || canvasX >= area.right || canvasY < area.top || canvasY >= area.bottom)
                {
                    continue;
                }
                // Only a moving mouse changes the selection, so one that lies still doesn't fight the keyboard.
                if (moved && row != gState.row)
                {
                    gState.row = row;
                    PlaySound(AE_FRONTEND_HIGHLIGHT);
                }
                return input::Released(VK_LBUTTON) && row == gState.row;
            }
            return false;
        }

        void HandleLoadScreen(const CMenuManager& menu, const load_screen::Keys& keys)
        {
            if (keys.up != keys.down)
            {
                PlaySound(AE_FRONTEND_HIGHLIGHT);
            }
            const std::optional<load_screen::Action> action = load_screen::HandleInput(keys);
            if (keys.accept || keys.remove || keys.back)
            {
                PlaySound(keys.accept || keys.remove ? AE_FRONTEND_SELECT : AE_FRONTEND_BACK);
            }
            if (!action)
            {
                return;
            }
            if (action->kind == load_screen::Action::Kind::Back)
            {
                gState.loadScreenSince.reset();
                RememberMouse(menu);
            }
            else if (!game_start::LoadSave(action->slot))
            {
                load_screen::MarkDamaged(action->slot); // the save is gone or damaged: say so and stay
            }
        }

        void HandleMap(const CMenuManager& menu)
        {
            if (!BackPressed())
            {
                map_screen::HandleInput();
                return;
            }
            PlaySound(AE_FRONTEND_BACK);
            if (map_screen::GoBack())
            {
                return;
            }
            map_screen::Close();
            RememberMouse(menu);
        }

        void HandleInput(CMenuManager& menu)
        {
            // The settings screen reads its own keys while it is open.
            if (settings_screen::IsOpen())
            {
                return;
            }
            if (gState.closingAt)
            {
                if (MillisecondsSince(*gState.closingAt) >= kCloseMs)
                {
                    menu.m_bShutDownFrontEndRequested = true; // CMenuManager::m_bDontDrawFrontEnd: the game closes it
                }
                return;
            }
            if (map_screen::IsOpen())
            {
                HandleMap(menu);
                return;
            }

            const bool clicked = !gState.loadScreenSince && HandleMouse(menu);
            const CPad* pad = CPad::GetPad(0);
            // The game's own checks add the gamepad: the D-pad and the left stick.
            const bool up = input::PressedOrRepeated(VK_UP) || menu.CheckFrontEndUpInput();
            const bool down = input::PressedOrRepeated(VK_DOWN) || menu.CheckFrontEndDownInput();
            const bool accept =
                input::Pressed(VK_RETURN) || Pressed(pad->NewState.ButtonCross, pad->OldState.ButtonCross);
            const bool back = BackPressed();
            if (up || down || accept || back)
            {
                menu.m_bShowMouse = false;
            }

            if (gState.loadScreenSince)
            {
                const bool remove =
                    input::Pressed(VK_DELETE) || Pressed(pad->NewState.ButtonSquare, pad->OldState.ButtonSquare);
                HandleLoadScreen(menu, {.up = up, .down = down, .accept = accept, .remove = remove, .back = back});
                return;
            }

            if (gState.question != Question::None)
            {
                if (accept || back)
                {
                    Answer(accept);
                }
                return;
            }

            const std::span<const Item> items = Items(gState.page);
            const int count = static_cast<int>(items.size());
            if (up != down)
            {
                gState.row = (gState.row + (down ? 1 : -1) + count) % count;
                PlaySound(AE_FRONTEND_HIGHLIGHT);
            }

            if (accept || clicked)
            {
                Activate(menu, items[gState.row].action);
            }
            else if (back)
            {
                if (gState.page == Page::Game)
                {
                    PlaySound(AE_FRONTEND_BACK);
                    BackToMainPage(menu);
                }
                else
                {
                    Resume();
                }
            }
        }

        // --- Drawing --------------------------------------------------------------------------------

        std::span<const Prompt> CurrentPrompts()
        {
            static constexpr Text kSelect{"SELECT", "CHOISIR", "AUSWÄHLEN", "SELEZIONA", "SELECCIONAR"};
            static constexpr Text kResume{"RESUME", "REPRENDRE", "FORTSETZEN", "RIPRENDI", "REANUDAR"};
            static constexpr Text kBack{"BACK", "RETOUR", "ZURÜCK", "INDIETRO", "ATRÁS"};
            static constexpr Text kYes{"YES", "OUI", "JA", "SÌ", "SÍ"};
            static constexpr Text kNo{"NO", "NON", "NEIN", "NO", "NO"};
            static constexpr Text kNewGameQuestion{
                "START A NEW GAME? UNSAVED PROGRESS WILL BE LOST.",
                "NOUVELLE PARTIE\u00A0? LA PROGRESSION NON SAUVEGARDÉE SERA PERDUE.",
                "NEUES SPIEL STARTEN? NICHT GESPEICHERTER FORTSCHRITT GEHT VERLOREN.",
                "NUOVA PARTITA? I PROGRESSI NON SALVATI ANDRANNO PERSI.",
                "¿NUEVA PARTIDA? SE PERDERÁ EL PROGRESO NO GUARDADO."};
            static constexpr Text kQuitQuestion{
                "QUIT TO DESKTOP? UNSAVED PROGRESS WILL BE LOST.",
                "QUITTER VERS LE BUREAU\u00A0? LA PROGRESSION NON SAUVEGARDÉE SERA PERDUE.",
                "ZUM DESKTOP BEENDEN? NICHT GESPEICHERTER FORTSCHRITT GEHT VERLOREN.",
                "USCIRE AL DESKTOP? I PROGRESSI NON SALVATI ANDRANNO PERSI.",
                "¿SALIR AL ESCRITORIO? SE PERDERÁ EL PROGRESO NO GUARDADO."};

            static constexpr std::array<Prompt, 2> kMain{{{kSelect, "ENTER"}, {kResume, "ESC"}}};
            static constexpr std::array<Prompt, 2> kPage{{{kSelect, "ENTER"}, {kBack, "BACKSPACE"}}};
            static constexpr std::array<Prompt, 3> kNewGame{{{kNewGameQuestion}, {kYes, "ENTER"}, {kNo, "BACKSPACE"}}};
            static constexpr std::array<Prompt, 3> kQuit{{{kQuitQuestion}, {kYes, "ENTER"}, {kNo, "BACKSPACE"}}};

            switch (gState.question)
            {
            case Question::NewGame:
                return kNewGame;
            case Question::QuitGame:
                return kQuit;
            case Question::None:
                break;
            }
            if (gState.page == Page::Main)
            {
                return kMain;
            }
            return kPage;
        }

        // The game's own cursor picture, at the size of the stock menu's.
        void DrawMouse(CMenuManager& menu)
        {
            const float size = 40.0f * render::Canvas(SCREEN_WIDTH, SCREEN_HEIGHT).Scale();
            const float x = static_cast<float>(gState.mouseX);
            const float y = static_cast<float>(gState.mouseY);
            menu.FrontEndSprites[MENUSPRITE_MOUSE].Draw(CRect(x, y, x + size, y + size), CRGBA(255, 255, 255, 255));
        }

        void DrawMenu(CMenuManager& menu)
        {
            if (settings_screen::IsOpen())
            {
                // The settings fade in, so something has to be behind them.
                const render::Canvas canvas(SCREEN_WIDTH, SCREEN_HEIGHT);
                {
                    render::Painter painter(canvas);
                    pause_backdrop::Draw(painter, 1.0f);
                }
                settings_screen::Draw();
                return;
            }

            if (map_screen::IsOpen())
            {
                map_screen::Draw();
                return;
            }

            if (gState.loadScreenSince)
            {
                // It fades in over the picture behind the menu, as the settings do.
                const render::Canvas canvas(SCREEN_WIDTH, SCREEN_HEIGHT);
                render::Painter painter(canvas);
                pause_backdrop::Draw(painter, 1.0f);
                load_screen::Draw(painter, std::min(1.0f, MillisecondsSince(*gState.loadScreenSince) / kLoadScreenFadeMs));
                return;
            }

            // The bar covers the same part of the remaining way in the same time, whatever the frame rate.
            const float target = static_cast<float>(gState.row);
            gState.highlight = std::lerp(target, gState.highlight, std::exp(-MillisecondsSince(gState.drawnAt) / kHighlightMs));
            gState.drawnAt = Clock::now();

            std::vector<RowView> rows;
            for (const Item& item : Items(gState.page))
            {
                rows.push_back(item.view);
            }
            View view{
                .rows = rows,
                .selected = gState.row,
                .highlight = gState.highlight,
                .prompts = CurrentPrompts(),
                .open = Openness(),
            };
            if (gState.page == Page::Game)
            {
                view.heading = kGameHeading;
            }

            {
                const render::Canvas canvas(SCREEN_WIDTH, SCREEN_HEIGHT);
                render::Painter painter(canvas);
                Draw(painter, view);
            }
            if (menu.m_bShowMouse && !gState.closingAt)
            {
                DrawMouse(menu);
            }
        }

        // --- Opening and closing --------------------------------------------------------------------

        bool EscJustPressed()
        {
            return CPad::NewKeyState.esc && !CPad::OldKeyState.esc;
        }

        void OnOpened(const CMenuManager& menu)
        {
            ShowPage(Page::Main, 0);
            gState.loadScreenSince.reset();
            gState.openedAt = gState.drawnAt = Clock::now();
            gState.closingAt.reset();
            gState.mouseX = menu.m_nMouseTempPosX;
            gState.mouseY = menu.m_nMouseTempPosY;
            log::Info("Pause menu opened");
        }

        // Opens the menu now that the picture behind it has been taken. The game decides for itself whether it
        // may open (not during a cutscene, for example): it gets the same key press or request again.
        void FinishOpening(CMenuManager* menu)
        {
            const Opening opening = gState.opening;
            gState.opening = Opening::None;

            const short newEsc = CPad::NewKeyState.esc;
            const short oldEsc = CPad::OldKeyState.esc;
            if (opening == Opening::ByEsc)
            {
                CPad::NewKeyState.esc = 1;
                CPad::OldKeyState.esc = 0;
            }
            else
            {
                menu->m_bStartUpFrontEndRequested = true;
            }
            gState.hideFrames = true;
            MenuClosingHook().thiscall<void>(menu);
            gState.hideFrames = false;
            // The menu clears the keyboard state when it opens. When it didn't, put the real state back.
            if (opening == Opening::ByEsc && !menu->m_bMenuActive)
            {
                CPad::NewKeyState.esc = newEsc;
                CPad::OldKeyState.esc = oldEsc;
            }

            if (menu->m_bMenuActive)
            {
                OnOpened(*menu);
            }
            else
            {
                pause_backdrop::Release();
            }
        }

        // Replaces CMenuManager::CheckForMenuClosing.
        void __fastcall CheckForMenuClosing(CMenuManager* menu, void*)
        {
            const bool wasActive = menu->m_bMenuActive;

            // The game asks to leave the menu, or opens the save menu at a save point: nothing for us to do.
            if (!menu->m_bShutDownFrontEndRequested && !menu->m_bSaveMenuActive)
            {
                // No pause menu over the start screen: neither by Esc, which means Back there, nor by the
                // request the game makes when its window comes back to the front after Alt+Tab.
                if (!wasActive && panorama::HoldsGame())
                {
                    menu->m_bStartUpFrontEndRequested = false;
                    gState.opening = Opening::None;
                    return;
                }

                // On our pages Esc is handled in HandleInput. The game would close the whole menu.
                if (wasActive && !menu->m_bStartUpFrontEndRequested && ReplacedPage(*menu))
                {
                    return;
                }

                if (!wasActive && gState.opening != Opening::None)
                {
                    if (pause_backdrop::IsReady() || ++gState.framesWaited >= kMaxFramesToWait)
                    {
                        FinishOpening(menu);
                    }
                    return;
                }

                if (!wasActive && !menu->m_bGameNotLoaded && (menu->m_bStartUpFrontEndRequested || EscJustPressed()))
                {
                    gState.opening = menu->m_bStartUpFrontEndRequested ? Opening::ByRequest : Opening::ByEsc;
                    gState.framesWaited = 0;
                    menu->m_bStartUpFrontEndRequested = false;
                    pause_backdrop::Request();
                    return;
                }
            }

            map_screen::Close(); // closing the menu saves the settings, and the map has changed one of them
            MenuClosingHook().thiscall<void>(menu);
            if (wasActive && !menu->m_bMenuActive)
            {
                pause_backdrop::Release();
                log::Info("Pause menu closed");
            }
        }

        // Replaces CMenuManager::UserInput.
        void __fastcall UserInput(CMenuManager* menu, void*)
        {
            const std::optional<Page> page = ReplacedPage(*menu);
            if (!page)
            {
                UserInputHook().thiscall<void>(menu);
                return;
            }
            FollowStockPage(*menu, *page);
            HandleInput(*menu);
        }

        // Replaces CMenuManager::DrawBackground.
        void __fastcall DrawBackground(CMenuManager* menu, void*)
        {
            const std::optional<Page> page = ReplacedPage(*menu);
            if (!page)
            {
                DrawBackgroundHook().thiscall<void>(menu);
                return;
            }
            FollowStockPage(*menu, *page);
            DrawMenu(*menu);
        }

        // Replaces DoRWStuffEndOfFrame.
        void __cdecl EndOfFrame()
        {
            if (gState.hideFrames)
            {
                RwCameraEndUpdate(Scene.m_pCamera); // everything the game does here, except showing the frame
                return;
            }
            EndOfFrameHook().ccall<void>();
        }

        bool Hook(SafetyHookInline& hook, std::uintptr_t address, void* replacement, const char* name)
        {
            hook = safetyhook::create_inline(reinterpret_cast<void*>(address), replacement);
            if (!hook)
            {
                log::Error("Couldn't hook {} at 0x{:X}", name, address);
                return false;
            }
            return true;
        }
    }

    void Install()
    {
        pause_backdrop::Install();

        // Drawing and input only work together. If either can't be replaced, the stock pause menu stays.
        if (!Hook(DrawBackgroundHook(), kDrawBackground, reinterpret_cast<void*>(&DrawBackground),
                  "CMenuManager::DrawBackground") ||
            !Hook(UserInputHook(), kUserInput, reinterpret_cast<void*>(&UserInput), "CMenuManager::UserInput") ||
            !Hook(MenuClosingHook(), kCheckForMenuClosing, reinterpret_cast<void*>(&CheckForMenuClosing),
                  "CMenuManager::CheckForMenuClosing"))
        {
            DrawBackgroundHook() = {};
            UserInputHook() = {};
            log::Error("The stock pause menu stays, and Esc can open it on the start screen");
            return;
        }

        if (!Hook(EndOfFrameHook(), kEndOfFrame, reinterpret_cast<void*>(&EndOfFrame), "DoRWStuffEndOfFrame"))
        {
            log::Warning("The screen will flash black when the pause menu opens");
        }
    }
}
