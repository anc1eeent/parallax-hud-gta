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
#include <utility>
#include <vector>

#include "core/Guard.h"
#include "core/Input.h"
#include "core/Log.h"
#include "core/Watch.h"
#include "core/render/Canvas.h"
#include "core/render/Painter.h"
#include "games/sa/BriefPage.h"
#include "games/sa/CjPage.h"
#include "games/sa/GameLoop.h"
#include "games/sa/GameStart.h"
#include "games/sa/Hooks.h"
#include "games/sa/LoadScreen.h"
#include "games/sa/Loading.h"
#include "games/sa/Localization.h"
#include "games/sa/MenuKeys.h"
#include "games/sa/Multiplayer.h"
#include "games/sa/PageFade.h"
#include "games/sa/Panorama.h"
#include "games/sa/PauseBackdrop.h"
#include "games/sa/PauseMenuView.h"
#include "games/sa/SettingsScreen.h"
#include "games/sa/StartScreen.h"
#include "games/sa/StatsPage.h"
#include "games/sa/Tabs.h"
#include "games/sa/Widgets.h"
#include "games/sa/map/GameInfo.h"
#include "games/sa/map/MapScreen.h"

namespace parallax::sa::pause_menu
{
    namespace
    {
        using Clock = std::chrono::steady_clock;
        using icons::Icon;
        using gamepad::Button;
        using localization::Text;
        using localization::Tr;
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
            {{{"Map", "Carte", "Karte", "Mappa", "Mapa", "Карта", "Карта", "Mapa",
               "Harita"}, Icon::Map}, Action::OpenMap, 2},
            {{{"Game", "Partie", "Spiel", "Partita", "Partida", "Гра", "Игра",
               "Jogo", "Oyun"}, Icon::Game}, Action::OpenGame, 1},
            {{{"Brief", "Briefing", "Briefing", "Briefing", "Informe", "Брифінг",
               "Брифинг", "Resumo", "Özet"}, Icon::Brief}, Action::OpenBrief, 4},
            {{{"Stats", "Statistiques", "Statistiken", "Statistiche", "Estadísticas", "Статистика",
               "Статистика", "Estatísticas", "İstatistikler"}, Icon::Stats},
             Action::OpenStats,
             3},
            {{{"Settings", "Paramètres", "Einstellungen", "Impostazioni", "Ajustes", "Налаштування",
               "Настройки", "Configurações", "Ayarlar"}, Icon::Settings},
             Action::OpenSettings,
             5},
            {{{"Quit Game", "Quitter le jeu", "Spiel beenden", "Esci dal gioco", "Salir del juego", "Вийти з гри",
               "Выйти из игры", "Sair do jogo", "Oyundan Çık"}, Icon::Quit},
             Action::QuitGame,
             6},
        }};
        // On a server there is no game to load or to start again, no story to read about, and the server keeps the
        // progress.
        constexpr std::array<Item, 3> kMultiplayerItems{kMainItems[0], kMainItems[4], kMainItems[5]};
        static_assert(kMultiplayerItems[0].action == Action::OpenMap &&
                      kMultiplayerItems[1].action == Action::OpenSettings &&
                      kMultiplayerItems[2].action == Action::QuitGame);

        constexpr Text kGameHeading{"Game", "Partie", "Spiel", "Partita", "Partida", "Гра", "Игра", "Jogo", "Oyun"};
        // Saves are deleted on the Load Game screen.
        constexpr std::array<Item, 2> kGameItems{{
            {{{"Load Game", "Charger une partie", "Spiel laden", "Carica partita", "Cargar partida",
               "Завантажити гру", "Загрузить игру", "Carregar jogo", "Oyun Yükle"}, {}},
             Action::LoadGame,
             1},
            {{{"New Game", "Nouvelle partie", "Neues Spiel", "Nuova partita", "Nueva partida", "Нова гра",
               "Новая игра", "Novo jogo", "Yeni Oyun"}, {}},
             Action::NewGame,
             0},
        }};

        // --- State ----------------------------------------------------------------------------------

        enum class Page
        {
            Main,
            Game,
            Save, // at a save point; the Load Game screen covers it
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
            std::optional<tabs::Tab> tab; // covers the menu too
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
            case MENUPAGE_CHOOSE_SAVE_SLOT:
            case MENUPAGE_GAME_WARNING_DONT_SAVE: // the stock warning about cheats; the mod's comes with the question
                return Page::Save;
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
            if (multiplayer::IsActive())
            {
                return kMultiplayerItems;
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

        // Takes the mouse as it is. Another screen covered the menu, and what the mouse did there shouldn't
        // change the selection here.
        void RememberMouse(const CMenuManager& menu)
        {
            gState.mouseX = std::clamp(menu.m_nMouseTempPosX, 0, static_cast<int>(SCREEN_WIDTH));
            gState.mouseY = std::clamp(menu.m_nMouseTempPosY, 0, static_cast<int>(SCREEN_HEIGHT));
        }

        void CloseTab()
        {
            map_screen::Close();
            cj_page::Close();
            gState.tab.reset();
        }

        void OpenTab(CMenuManager& menu, tabs::Tab tab)
        {
            CloseTab();
            switch (tab)
            {
            case tabs::Tab::Cj:
                log::Info("Menu: CJ");
                cj_page::Open();
                break;
            case tabs::Tab::Map:
            {
                // If the files of the game can't be read, there is still the stock map.
                bool isOpen = false;
                Guarded("opening the map", [&isOpen] { isOpen = map_screen::Open(); });
                if (!isOpen)
                {
                    log::Warning("Menu: the stock map opens");
                    map_screen::Close();
                    menu.SwitchToNewScreen(MENUPAGE_MAP);
                    return;
                }
                break;
            }
            case tabs::Tab::Brief:
                log::Info("Menu: Brief");
                brief_page::Open();
                break;
            case tabs::Tab::Stats:
                log::Info("Menu: Stats");
                stats_page::Open();
                break;
            }
            gState.tab = tab;
        }

        // Leaves the tabs for the menu, with the item of the tab selected. CJ has none: his tab is the neighbor of the map.
        void BackFromTab(const CMenuManager& menu)
        {
            const Action action = gState.tab == tabs::Tab::Brief   ? Action::OpenBrief
                                  : gState.tab == tabs::Tab::Stats ? Action::OpenStats
                                                                   : Action::OpenMap;
            CloseTab();
            ShowPage(Page::Main, FindRow(Page::Main, [action](const Item& item) { return item.action == action; }));
            RememberMouse(menu);
        }

        void Activate(CMenuManager& menu, Action action)
        {
            PlaySound(AE_FRONTEND_SELECT);
            switch (action)
            {
            case Action::OpenMap:
                OpenTab(menu, tabs::Tab::Map);
                break;
            case Action::OpenGame:
                OpenGamePage(menu);
                break;
            case Action::OpenBrief:
                OpenTab(menu, tabs::Tab::Brief);
                break;
            case Action::OpenStats:
                OpenTab(menu, tabs::Tab::Stats);
                break;
            case Action::OpenSettings:
                settings_screen::Open(settings_screen::Host::PauseMenu);
                break;
            case Action::LoadGame:
                log::Info("Menu: Load Game");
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
                loading::ShowNewGame(loading::Arrival::AtOnce);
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

        struct Mouse
        {
            render::Vec2 point; // on the canvas
            bool moved = false;
        };

        // Nothing while the mouse is hidden: until it moves for the first time, and after every key.
        std::optional<Mouse> ReadMouse(CMenuManager& menu)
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
                menu_keys::UseKeyboard();
            }
            if (!menu.m_bShowMouse)
            {
                return std::nullopt;
            }
            const render::Canvas canvas(SCREEN_WIDTH, SCREEN_HEIGHT);
            return Mouse{{canvas.FromScreen(static_cast<float>(x)), canvas.FromScreen(static_cast<float>(y))}, moved};
        }

        // Moves the selection to the row that the mouse points at, and returns true if it was clicked.
        bool HandleMouse(const Mouse& mouse)
        {
            const int count = static_cast<int>(Items(gState.page).size());
            for (int row = 0; row < count; ++row)
            {
                const render::Rect area = RowArea(gState.page != Page::Main, static_cast<float>(row));
                if (mouse.point.x < area.left || mouse.point.x >= area.right || mouse.point.y < area.top ||
                    mouse.point.y >= area.bottom)
                {
                    continue;
                }
                // Only a moving mouse changes the selection, so one that lies still doesn't fight the keyboard.
                if (mouse.moved && row != gState.row)
                {
                    gState.row = row;
                    PlaySound(AE_FRONTEND_HIGHLIGHT);
                }
                return input::Released(VK_LBUTTON) && row == gState.row;
            }
            return false;
        }

        void HandleLoadScreen(CMenuManager& menu)
        {
            const load_screen::Keys keys{.up = menu_keys::Up(),
                                         .down = menu_keys::Down(),
                                         .accept = menu_keys::Accept(),
                                         .remove = menu_keys::Remove(),
                                         .back = menu_keys::Back()};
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
            switch (action->kind)
            {
            case load_screen::Action::Kind::Back:
                if (gState.page == Page::Save)
                {
                    menu.m_bShutDownFrontEndRequested = true; // back to the game, whether it was saved or not
                    break;
                }
                gState.loadScreenSince.reset();
                RememberMouse(menu);
                break;
            case load_screen::Action::Kind::Load:
                loading::ShowSave(action->slot, loading::Arrival::AtOnce);
                if (!game_start::LoadSave(action->slot))
                {
                    loading::Cancel();
                    load_screen::MarkDamaged(action->slot); // the save is gone or damaged: say so and stay
                }
                break;
            case load_screen::Action::Kind::Save:
                load_screen::ShowSaved(game_start::SaveGame(action->slot));
                break;
            }
        }

        // The keys and the mouse on the open tab. The bar with the tabs works on all of them.
        void HandleTab(CMenuManager& menu)
        {
            const bool isMap = gState.tab == tabs::Tab::Map;
            if (isMap && map_screen::TakesAllKeys())
            {
                map_screen::HandleInput();
                return;
            }

            const std::optional<Mouse> mouse = ReadMouse(menu);
            const std::optional<tabs::Tab> clicked =
                mouse && input::Pressed(VK_LBUTTON) ? tabs::At(mouse->point) : std::nullopt;
            const bool previous = menu_keys::PreviousTab();
            const bool next = menu_keys::NextTab();
            if (!multiplayer::IsActive() && (previous != next || clicked))
            {
                const tabs::Tab tab = clicked.value_or(tabs::Neighbor(*gState.tab, next ? 1 : -1));
                if (tab != gState.tab)
                {
                    PlaySound(AE_FRONTEND_HIGHLIGHT);
                    OpenTab(menu, tab);
                }
                return;
            }
            if (menu_keys::Pause())
            {
                PlaySound(AE_FRONTEND_BACK);
                BackFromTab(menu);
                Resume();
                return;
            }
            if (menu_keys::Back())
            {
                PlaySound(AE_FRONTEND_BACK);
                if (!isMap || !map_screen::GoBack()) // the map leaves the lists of its index first
                {
                    BackFromTab(menu);
                }
                return;
            }

            if (isMap)
            {
                map_screen::HandleInput();
                return;
            }
            if (gState.tab == tabs::Tab::Cj)
            {
                cj_page::HandleInput();
                return;
            }
            const std::optional<render::Vec2> pointed = mouse && mouse->moved ? std::optional(mouse->point) : std::nullopt;
            const bool changed = gState.tab == tabs::Tab::Brief ? brief_page::HandleInput(pointed)
                                                                : stats_page::HandleInput(pointed);
            if (changed)
            {
                PlaySound(AE_FRONTEND_HIGHLIGHT);
            }
            if (menu_keys::Up() || menu_keys::Down())
            {
                menu.m_bShowMouse = false;
            }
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
            if (gState.loadScreenSince)
            {
                HandleLoadScreen(menu);
                return;
            }
            if (gState.tab)
            {
                HandleTab(menu);
                return;
            }

            const std::optional<Mouse> mouse = ReadMouse(menu);
            const bool clicked = mouse && gState.question == Question::None && HandleMouse(*mouse);
            const bool up = menu_keys::Up();
            const bool down = menu_keys::Down();
            const bool accept = menu_keys::Accept();
            const bool back = menu_keys::Back();
            if (up || down || accept || back)
            {
                menu.m_bShowMouse = false;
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

            if (menu_keys::Pause())
            {
                Resume();
            }
            else if (accept || clicked)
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
            static constexpr Text kSelect{"SELECT", "CHOISIR", "AUSWÄHLEN", "SELEZIONA", "SELECCIONAR", "ВИБРАТИ",
                                          "ВЫБРАТЬ", "SELECIONAR", "SEÇ"};
            static constexpr Text kResume{"RESUME", "REPRENDRE", "FORTSETZEN", "RIPRENDI", "REANUDAR", "ПРОДОВЖИТИ",
                                          "ПРОДОЛЖИТЬ", "RETOMAR", "DEVAM ET"};
            static constexpr Text kBack{"BACK", "RETOUR", "ZURÜCK", "INDIETRO", "ATRÁS", "НАЗАД", "НАЗАД", "VOLTAR",
                                        "GERİ"};
            static constexpr std::array<Prompt, 2> kMain{{{kSelect, "ENTER", Button::A}, {kResume, "ESC", Button::B}}};
            static constexpr std::array<Prompt, 2> kPage{{{kSelect, "ENTER", Button::A}, {kBack, "BACKSPACE", Button::B}}};
            if (gState.question != Question::None)
            {
                return {}; // the question has its own
            }
            if (gState.page == Page::Main)
            {
                return kMain;
            }
            return kPage;
        }

        void DrawQuestion(render::Painter& painter)
        {
            static constexpr Text kNewGame{"Start a new game?", "Commencer une nouvelle partie\u00A0?", "Neues Spiel starten?",
                                           "Iniziare una nuova partita?", "¿Empezar una partida nueva?", "Почати нову гру?",
                                           "Начать новую игру?", "Começar um novo jogo?",
                                           "Yeni bir oyuna başlansın mı?"};
            static constexpr Text kQuit{"Quit to Desktop?", "Quitter vers le bureau\u00A0?", "Zum Desktop beenden?",
                                        "Uscire al desktop?", "¿Salir al escritorio?", "Вийти з гри?", "Выйти из игры?",
                                        "Sair para a área de trabalho?", "Masaüstüne çıkılsın mı?"};
            static constexpr Text kLeavesServer{"You will leave the server.", "Vous quitterez le serveur.",
                                                "Du verlässt damit den Server.", "Lascerai il server.",
                                                "Abandonarás el servidor.", "Ви покинете сервер.", "Вы покинете сервер.",
                                                "Você vai sair do servidor.", "Sunucudan ayrılacaksınız."};
            switch (gState.question)
            {
            case Question::NewGame:
                widgets::DrawQuestion(painter, kNewGame, Tr(widgets::kProgressLost), widgets::YesOrNo(), 1.0f);
                break;
            case Question::QuitGame:
                widgets::DrawQuestion(painter, kQuit, Tr(multiplayer::IsActive() ? kLeavesServer : widgets::kProgressLost),
                                      widgets::YesOrNo(), 1.0f);
                break;
            case Question::None:
                break;
            }
        }

        // The game's own cursor picture, at the size of the stock menu's.
        void DrawMouse(CMenuManager& menu)
        {
            const float size = 40.0f * render::Canvas(SCREEN_WIDTH, SCREEN_HEIGHT).Scale();
            const float x = static_cast<float>(gState.mouseX);
            const float y = static_cast<float>(gState.mouseY);
            menu.FrontEndSprites[MENUSPRITE_MOUSE].Draw(CRect(x, y, x + size, y + size), CRGBA(255, 255, 255, 255));
        }

        void DrawTab()
        {
            if (gState.tab == tabs::Tab::Map)
            {
                map_screen::Draw();
                return;
            }
            const render::Canvas canvas(SCREEN_WIDTH, SCREEN_HEIGHT);
            {
                render::Painter painter(canvas);
                tabs::DrawBackground(painter);
            }
            if (gState.tab == tabs::Tab::Cj)
            {
                cj_page::DrawModel();
            }
            render::Painter painter(canvas);
            std::span<const Prompt> prompts;
            switch (*gState.tab)
            {
            case tabs::Tab::Cj:
                cj_page::Draw(painter);
                prompts = cj_page::Prompts();
                break;
            case tabs::Tab::Brief:
                brief_page::Draw(painter);
                prompts = brief_page::Prompts();
                break;
            case tabs::Tab::Stats:
                stats_page::Draw(painter);
                prompts = stats_page::Prompts();
                break;
            case tabs::Tab::Map: // draws its own
                break;
            }
            tabs::DrawBar(painter, *gState.tab, game_info::Time(), game_info::Money(), 1.0f);
            widgets::DrawPrompts(painter, prompts, 1.0f);
        }

        void DrawLoadScreen()
        {
            // At a save point there is no page before it, so it fades in over a plain background.
            const float opacity = gState.page == Page::Save
                                      ? std::min(1.0f, MillisecondsSince(*gState.loadScreenSince) / kLoadScreenFadeMs)
                                      : 1.0f;
            const render::Canvas canvas(SCREEN_WIDTH, SCREEN_HEIGHT);
            render::Painter painter(canvas);
            pause_backdrop::Draw(painter, 1.0f);
            load_screen::Draw(painter, opacity);
        }

        // The menu itself: the panel on the left, over the picture of the game.
        void DrawPanel()
        {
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

            const render::Canvas canvas(SCREEN_WIDTH, SCREEN_HEIGHT);
            render::Painter painter(canvas);
            Draw(painter, view);
            DrawQuestion(painter);
        }

        // A number of its own for everything that can fill the screen, so that a change of it is noticed.
        int PageOnScreen()
        {
            constexpr int kLoadScreen = 10;
            constexpr int kSettings = 100;
            constexpr int kTabs = 200;
            constexpr int kNextTab = 100; // leaves room for the sections of every tab
            if (settings_screen::IsOpen())
            {
                return kSettings + settings_screen::OpenTab();
            }
            if (!gState.tab)
            {
                return gState.loadScreenSince ? kLoadScreen : static_cast<int>(gState.page);
            }
            int section = 0;
            switch (*gState.tab)
            {
            case tabs::Tab::Cj:
                break;
            case tabs::Tab::Map:
                section = map_screen::IsFlat() ? 1 : 0;
                break;
            case tabs::Tab::Brief:
                section = brief_page::OpenSection();
                break;
            case tabs::Tab::Stats:
                section = stats_page::OpenSection();
                break;
            }
            return kTabs + kNextTab * static_cast<int>(*gState.tab) + section;
        }

        void DrawMenu(CMenuManager& menu)
        {
            bool showsMouse = menu.m_bShowMouse && !gState.closingAt;
            if (settings_screen::IsOpen())
            {
                settings_screen::Draw();
                showsMouse = false;
            }
            else if (gState.tab)
            {
                DrawTab();
                showsMouse = showsMouse && gState.tab != tabs::Tab::Map; // it has a pointer of its own
            }
            else if (gState.loadScreenSince)
            {
                DrawLoadScreen();
                showsMouse = false;
            }
            else
            {
                DrawPanel();
            }

            page_fade::Finish(PageOnScreen());
            if (showsMouse) // after the fading, so that there is always just one
            {
                DrawMouse(menu);
            }
        }

        // --- Opening and closing --------------------------------------------------------------------

        // Start on the gamepad does the same. The game itself doesn't know it: there GInput adds it.
        bool OpeningKeyPressed()
        {
            return (CPad::NewKeyState.esc && !CPad::OldKeyState.esc) || menu_keys::Pause() || menu_keys::PauseInGame();
        }

        void OnOpened(const CMenuManager& menu)
        {
            ShowPage(Page::Main, 0);
            page_fade::Release();
            gState.loadScreenSince.reset();
            gState.tab.reset();
            gState.openedAt = gState.drawnAt = Clock::now();
            gState.closingAt.reset();
            gState.mouseX = menu.m_nMouseTempPosX;
            gState.mouseY = menu.m_nMouseTempPosY;
            log::Info("Pause menu opened{}", menu_keys::ByGamepad() ? " with the gamepad" : "");
        }

        // Opens the menu now that the picture behind it has been taken. The game decides for itself whether it
        // may open (not during a cutscene, for example): it gets the same key press or request again.
        void FinishOpening(CMenuManager* menu)
        {
            const Opening opening = gState.opening;
            gState.opening = Opening::None;

            const short newEsc = CPad::NewKeyState.esc;
            const short oldEsc = CPad::OldKeyState.esc;
            // GInput changes the game's check: a Start that was down in the frame before keeps the menu closed, even with
            // Esc. The player still holds it here, a few frames after the press.
            CPad& pad = *CPad::GetPad(menu->m_nPlayerNumber);
            const auto newStart = std::exchange(pad.NewState.Start, static_cast<short>(0));
            const auto oldStart = std::exchange(pad.OldState.Start, static_cast<short>(0));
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
            pad.NewState.Start = newStart;
            pad.OldState.Start = oldStart;
            // The menu clears the keyboard state when it opens. When it didn't, put the real state back.
            if (opening == Opening::ByEsc && !menu->m_bMenuActive)
            {
                CPad::NewKeyState.esc = newEsc;
                CPad::OldKeyState.esc = oldEsc;
            }

            if (menu->m_bMenuActive)
            {
                OnOpened(*menu);
                input::Consume(); // the press that opened the menu must not close it
            }
            else
            {
                log::Info("The game didn't let the pause menu open");
                pause_backdrop::Release();
            }
        }

        void OnOpenedForSaving(CMenuManager& menu)
        {
            menu.m_nCurrentMenuPage = MENUPAGE_CHOOSE_SAVE_SLOT; // without the stock page that warns about cheats
            OnOpened(menu);
            ShowPage(Page::Save, 0);
            log::Info("Menu: Save Game");
            load_screen::Open(load_screen::Host::SavePoint);
            gState.loadScreenSince = Clock::now();
            input::Consume();
        }

        // Replaces CMenuManager::CheckForMenuClosing.
        void __fastcall CheckForMenuClosing(CMenuManager* menu, void*)
        {
            const bool wasActive = menu->m_bMenuActive;

            // The game asks to leave the menu, or opens it at a save point.
            if (!menu->m_bShutDownFrontEndRequested && !menu->m_bSaveMenuActive)
            {
                // No pause menu over the start screen and the loading screen: neither by Esc, which means Back there, nor
                // by the request the game makes when its window comes back to the front after Alt+Tab.
                if (!wasActive && (panorama::HoldsGame() || loading::IsActive()))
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

                if (!wasActive && !menu->m_bGameNotLoaded && (menu->m_bStartUpFrontEndRequested || OpeningKeyPressed()))
                {
                    gState.opening = menu->m_bStartUpFrontEndRequested ? Opening::ByRequest : Opening::ByEsc;
                    gState.framesWaited = 0;
                    menu->m_bStartUpFrontEndRequested = false;
                    Guarded("taking the picture behind the menu", &pause_backdrop::Request);
                    return;
                }
            }

            // Closing the menu saves the settings, and the map has changed one of them.
            Guarded("closing a tab", &CloseTab);
            const bool opensForSaving = menu->m_bSaveMenuActive;
            gState.hideFrames = opensForSaving;
            MenuClosingHook().thiscall<void>(menu);
            gState.hideFrames = false;
            if (opensForSaving && menu->m_bMenuActive && ReplacedPage(*menu) == Page::Save)
            {
                Guarded("opening the saves", [menu] { OnOpenedForSaving(*menu); });
                return;
            }
            if (wasActive && !menu->m_bMenuActive && !menu->m_bGameNotLoaded)
            {
                pause_backdrop::Release();
                page_fade::Release();
                log::Info("Pause menu closed");
            }
        }

        constexpr const char* kReading = "reading the keys of the menu";
        constexpr const char* kDrawing = "drawing the menu";

        // Replaces CMenuManager::UserInput.
        void __fastcall UserInput(CMenuManager* menu, void*)
        {
            watch::Beat(); // the start menu has no world yet, and so no frames of CGame::Process
            if (start_screen::IsSimple())
            {
                Guarded(kReading, &start_screen::HandleInput);
                return;
            }
            const std::optional<Page> page = ReplacedPage(*menu);
            if (!page)
            {
                UserInputHook().thiscall<void>(menu);
                return;
            }
            Guarded(kReading, [&]
            {
                FollowStockPage(*menu, *page);
                HandleInput(*menu);
            });
        }

        // Replaces CMenuManager::DrawBackground.
        void __fastcall DrawBackground(CMenuManager* menu, void*)
        {
            if (start_screen::IsSimple())
            {
                Guarded(kDrawing, &start_screen::Draw);
                return;
            }
            const std::optional<Page> page = ReplacedPage(*menu);
            if (!page)
            {
                DrawBackgroundHook().thiscall<void>(menu);
                return;
            }
            Guarded(kDrawing, [&]
            {
                FollowStockPage(*menu, *page);
                DrawMenu(*menu);
            });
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
    }

    void Install()
    {
        pause_backdrop::Install();
        // A model of the open CJ tab belongs to RenderWare and must be freed before it shuts down.
        game_loop::BeforeExit("freeing the model of CJ", [] { cj_page::Close(); });

        // Drawing and input only work together. If either can't be replaced, the stock pause menu stays.
        if (!hooks::Create(DrawBackgroundHook(), kDrawBackground, reinterpret_cast<void*>(&DrawBackground),
                           "CMenuManager::DrawBackground") ||
            !hooks::Create(UserInputHook(), kUserInput, reinterpret_cast<void*>(&UserInput), "CMenuManager::UserInput") ||
            !hooks::Create(MenuClosingHook(), kCheckForMenuClosing, reinterpret_cast<void*>(&CheckForMenuClosing),
                           "CMenuManager::CheckForMenuClosing"))
        {
            DrawBackgroundHook() = {};
            UserInputHook() = {};
            log::Error("The stock pause menu stays, and Esc can open it on the start screen");
            return;
        }

        if (!hooks::Create(EndOfFrameHook(), kEndOfFrame, reinterpret_cast<void*>(&EndOfFrame), "DoRWStuffEndOfFrame"))
        {
            log::Warning("The screen will flash black when the pause menu opens");
        }
    }

    bool ReplacesStockPages()
    {
        return DrawBackgroundHook() && UserInputHook();
    }
}
