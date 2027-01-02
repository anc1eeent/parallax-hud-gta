#include "games/sa/map/MapScreen.h"

// <d3d9.h> brings in <windows.h>, whose min and max macros would break std::min and std::max.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX

#include <plugin.h>
#include <CMenuManager.h>
#include <RenderWare.h>
#include <extensions/Screen.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "core/Guard.h"
#include "core/Input.h"
#include "core/Log.h"
#include "core/Module.h"
#include "core/map/Camera.h"
#include "core/map/Renderer.h"
#include "core/map/Scene.h"
#include "core/render/Canvas.h"
#include "core/render/Painter.h"
#include "games/sa/GameLoop.h"
#include "games/sa/Localization.h"
#include "games/sa/ModSettings.h"
#include "games/sa/Multiplayer.h"
#include "games/sa/Widgets.h"
#include "games/sa/map/BugReport.h"
#include "games/sa/map/GameInfo.h"
#include "games/sa/map/MapBaking.h"
#include "games/sa/map/MapControls.h"
#include "games/sa/map/MapIcons.h"
#include "games/sa/map/MapMarks.h"
#include "games/sa/map/MapState.h"
#include "games/sa/map/MapTools.h"
#include "games/sa/map/MapView.h"
#include "games/sa/map/Projection.h"

namespace parallax::sa::map_screen
{
    namespace
    {
        using localization::Text;
        using gamepad::Button;
        using widgets::Prompt;

        // A function-local static, constructed on first use (see Log.cpp for why).
        State& Current()
        {
            static State state;
            return state;
        }

        IDirect3DDevice9* Device()
        {
            return static_cast<IDirect3DDevice9*>(RwD3D9GetCurrentD3DDevice());
        }

        float SecondsBetween(Clock::time_point from, Clock::time_point to)
        {
            return std::chrono::duration<float>(to - from).count();
        }

        // --- Loading --------------------------------------------------------------------------------

        // The speed of the map means nothing without the video card and the resolution.
        void LogVideoCard(IDirect3DDevice9* device)
        {
            map::ComPtr<IDirect3D9> direct3d;
            D3DDEVICE_CREATION_PARAMETERS created{};
            D3DADAPTER_IDENTIFIER9 card{};
            if (SUCCEEDED(device->GetDirect3D(&direct3d)) && SUCCEEDED(device->GetCreationParameters(&created)) &&
                SUCCEEDED(direct3d->GetAdapterIdentifier(created.AdapterOrdinal, 0, &card)))
            {
                log::Info("Map: {} at {}x{}", card.Description, static_cast<int>(SCREEN_WIDTH),
                          static_cast<int>(SCREEN_HEIGHT));
            }
        }

        // The scene is read when the map opens for the first time and stays in memory. Until its file is ready, a flat map
        // takes its place.
        bool HasScene()
        {
            State& state = Current();
            if (state.scene && !state.scene->isFlat)
            {
                return true;
            }
            IDirect3DDevice9* device = Device();
            if (!device)
            {
                return false;
            }
            if (const std::optional<std::filesystem::path> file = map_baking::SceneFile(); file && !state.failed)
            {
                std::optional<map::Scene> scene;
                Guarded("reading the 3D map", [&] { scene = map::LoadScene(device, *file); });
                if (scene)
                {
                    state.scene = std::move(scene);
                    LogVideoCard(device);
                    return true;
                }
                state.failed = true;
            }
            if (!state.scene)
            {
                if (const std::unique_ptr<map::FlatPicture> flat = map_baking::TakeFlatMap())
                {
                    Guarded("making the flat map", [&] { state.scene = map::MakeFlatScene(device, *flat); });
                }
                log::Info("Map: the 3D map isn't ready, so {}", state.scene ? "a flat one opens" : "the stock map opens");
            }
            return state.scene.has_value();
        }

        // Reads everything that lies on the map. The scene has to be there.
        void ReadContents(State& state)
        {
            const game_info::Player player = game_info::FindPlayer();
            state.onWaypoint = false;
            state.goal.reset();
            state.way = {};
            state.texts.clear();
            const map::HeightGrid& ground = state.scene->heights.surface;
            state.districts.Read(ground);
            if (mod_settings::MapFog() && !multiplayer::IsActive())
            {
                state.fog.Read(game_info::MarksHidden() ? std::nullopt : std::optional(map::GroundPoint{player.x, player.y}));
            }
            else
            {
                state.fog.Clear();
            }
            state.overlay.Read(state.districts, ground, state.fog, mod_settings::MapTerritories());
            state.names.Read(state.districts.All(), ground, state.fog);
            state.marks.Read(ground);
            state.index.Fill(state.marks.All(), state.districts, player.x, player.y);
        }

        // The flat map is only seen from above. The 3D map comes back to the view that the player has chosen for it.
        void ChooseView(State& state)
        {
            if (state.scene->isFlat)
            {
                if (!state.savedFlat)
                {
                    state.savedFlat = state.motion.IsFlat();
                }
                state.motion.SetFlat(true);
            }
            else if (state.savedFlat)
            {
                state.motion.SetFlat(*state.savedFlat);
                state.savedFlat.reset();
            }
        }

        // The 3D map takes the place of the flat one as soon as it is ready, but not while the player drags the map or reads
        // the index.
        void ReplaceFlatMap(State& state)
        {
            if (!state.scene->isFlat || state.failed || state.press || state.index.IsOpen() || !map_baking::SceneFile())
            {
                return;
            }
            if (HasScene() && !state.scene->isFlat)
            {
                log::Info("Map: the 3D map takes the place of the flat one");
                state.renderer.ReleaseVideoMemory(); // with the last picture
                ReadContents(state);
                ChooseView(state);
            }
        }

        // --- What the screen shows ------------------------------------------------------------------

        std::vector<Prompt> Prompts(const State& state)
        {
            static constexpr Text kCenter{"CENTER", "CENTRER", "ZENTRIEREN", "CENTRA", "CENTRAR", "ДО ГРАВЦЯ",
                                          "К ИГРОКУ", "CENTRALIZAR", "ORTALA"};
            static constexpr Text kFlatView{"2D VIEW", "VUE 2D", "2D-ANSICHT", "VISTA 2D", "VISTA 2D", "2D-ВИГЛЯД",
                                            "2D-ВИД", "VISTA 2D", "2B GÖRÜNÜM"};
            static constexpr Text kSpaceView{"3D VIEW", "VUE 3D", "3D-ANSICHT", "VISTA 3D", "VISTA 3D", "3D-ВИГЛЯД",
                                             "3D-ВИД", "VISTA 3D", "3B GÖRÜNÜM"};
            static constexpr Text kTurn{"ROTATE", "PIVOTER", "DREHEN", "RUOTA", "GIRAR", "ОБЕРТАТИ", "ПОВОРАЧИВАТЬ",
                                        "GIRAR", "DÖNDÜR"};
            static constexpr Text kHideTerritories{"HIDE TERRITORIES", "MASQUER TERRITOIRES", "REVIERE AUSBLENDEN",
                                                   "NASCONDI TERRITORI", "OCULTAR TERRITORIOS", "СХОВАТИ ТЕРИТОРІЇ",
                                                   "СКРЫТЬ ТЕРРИТОРИИ", "OCULTAR TERRITÓRIOS", "BÖLGELERİ GİZLE"};
            static constexpr Text kShowTerritories{"SHOW TERRITORIES", "AFFICHER TERRITOIRES", "REVIERE EINBLENDEN",
                                                   "MOSTRA TERRITORI", "MOSTRAR TERRITORIOS", "ПОКАЗАТИ ТЕРИТОРІЇ",
                                                   "ПОКАЗАТЬ ТЕРРИТОРИИ", "MOSTRAR TERRITÓRIOS", "BÖLGELERİ GÖSTER"};
            static constexpr Text kSet{"SET WAYPOINT", "PLACER UN REPÈRE", "WEGPUNKT SETZEN", "IMPOSTA TAPPA", "FIJAR DESTINO",
                                       "ПОСТАВИТИ МІТКУ", "ПОСТАВИТЬ МЕТКУ", "MARCAR DESTINO", "İŞARET KOY"};
            static constexpr Text kRemove{"REMOVE WAYPOINT", "RETIRER LE REPÈRE", "WEGPUNKT ENTFERNEN", "RIMUOVI TAPPA",
                                          "QUITAR DESTINO", "ПРИБРАТИ МІТКУ", "УБРАТЬ МЕТКУ", "REMOVER DESTINO",
                                          "İŞARETİ KALDIR"};
            static constexpr Text kIndex{"INDEX", "INDEX", "INDEX", "INDICE", "ÍNDICE", "ПОКАЖЧИК", "УКАЗАТЕЛЬ",
                                         "ÍNDICE", "DİZİN"};
            static constexpr Text kSelect{"SELECT", "CHOISIR", "AUSWÄHLEN", "SELEZIONA", "SELECCIONAR", "ВИБРАТИ",
                                          "ВЫБРАТЬ", "SELECIONAR", "SEÇ"};
            static constexpr Text kBack{"BACK", "RETOUR", "ZURÜCK", "INDIETRO", "ATRÁS", "НАЗАД", "НАЗАД", "VOLTAR",
                                        "GERİ"};

            const bool flat = state.motion.IsFlat();
            std::vector<Prompt> prompts;
            if (!state.marks.All().empty())
            {
                prompts.push_back({kIndex, "TAB", Button::Right});
            }
            if (!game_info::MarksHidden())
            {
                prompts.push_back({kCenter, "C", Button::LS});
            }
            if (!state.scene->isFlat)
            {
                prompts.push_back({flat ? kSpaceView : kFlatView, "T", Button::RS});
            }
            if (!flat)
            {
                prompts.push_back({kTurn, "Z / X", Button::RightStick});
            }
            if (state.overlay.HasTerritories())
            {
                prompts.push_back({mod_settings::MapTerritories() ? kHideTerritories : kShowTerritories, "G", Button::Y});
            }
            if (state.index.IsOpen() && !state.index.Place())
            {
                prompts.push_back({kSelect, "ENTER", Button::A});
            }
            else if (!game_info::MarksHidden())
            {
                prompts.push_back({state.onWaypoint ? kRemove : kSet, "ENTER", Button::X});
            }
            prompts.push_back({kBack, "BACKSPACE", Button::B});
            return prompts;
        }

        std::optional<PlayerMark> MarkPlayer(const Projection& projection)
        {
            if (game_info::MarksHidden())
            {
                return std::nullopt;
            }
            const game_info::Player player = game_info::FindPlayer();
            const std::optional<render::Vec2> position = projection.Place(player.x, player.y, player.z);
            // The arrow lies on the ground, so its direction on the screen follows from a second point ahead.
            constexpr float kAhead = 20.0f;
            const std::optional<render::Vec2> ahead =
                projection.Place(player.x - std::sin(player.heading) * kAhead,
                                 player.y + std::cos(player.heading) * kAhead, player.z, 1000.0f);
            if (!position || !ahead)
            {
                return std::nullopt;
            }
            return PlayerMark{*position, std::atan2(ahead->x - position->x, position->y - ahead->y)};
        }

        // Finds the way again when the waypoint has changed.
        void FollowWaypoint(State& state)
        {
            const std::optional<game_info::Place> goal =
                game_info::MarksHidden() ? std::nullopt : game_info::Waypoint();
            if (goal == state.goal)
            {
                return;
            }
            state.goal = goal;
            state.way = {};
            if (goal)
            {
                const game_info::Player player = game_info::FindPlayer();
                if (state.scene->isFlat) // it knows no roads
                {
                    state.way.length = std::hypot(goal->x - player.x, goal->y - player.y);
                }
                else
                {
                    state.way = FindWay(*state.scene, {player.x, player.y, player.z}, goal->x, goal->y);
                }
            }
            state.overlay.ShowRoute(state.way.points);
        }

        std::optional<render::Vec2> MarkWaypoint(const State& state, const Projection& projection)
        {
            if (!state.goal)
            {
                return std::nullopt;
            }
            const auto [x, y] = *state.goal;
            return projection.Place(x, y, state.scene->heights.surface.At(x, y));
        }

        // The district that the player points at; from afar, where only the names of counties are shown, the county.
        // Nobody knows what is in the fog.
        const District* DistrictAt(const State& state, const map::Vector& place)
        {
            if (state.fog.Hides(place.x, place.y))
            {
                return nullptr;
            }
            const bool counties = state.motion.Current().distance > kCountiesFrom;
            return counties ? state.districts.CountyAt(place.x, place.y) : state.districts.At(place.x, place.y);
        }

        // The place that is highlighted in the index. The ring stays on it until the player moves the map or points at
        // something else with the mouse.
        const blips::Blip* ChosenPlace(const State& state)
        {
            const blips::Blip* place = state.index.Place();
            const bool mouseOnMap = state.mousePoints && !MouseOnIndex(state);
            const map::View& target = state.motion.Target();
            return place && !mouseOnMap && std::hypot(target.x - place->x, target.y - place->y) < 1.0f ? place : nullptr;
        }

        // The name of the district around a place; empty in the fog.
        std::string DistrictName(const State& state, float x, float y)
        {
            return state.fog.Hides(x, y) ? std::string() : state.districts.NameAt(x, y);
        }

        // What the ring points at.
        std::optional<Card> DescribeTarget(const State& state)
        {
            const std::optional<MapMarks::Target> target = state.marks.Pointed();
            // To the waypoint it is the length of the route, to other places the direct way.
            const std::string wayLength = game_info::Distance(state.way.length);
            if (!target)
            {
                return state.onWaypoint ? std::optional(Card{game_info::WaypointName(),
                                                             DistrictName(state, state.goal->x, state.goal->y), wayLength})
                                        : std::nullopt;
            }
            const blips::Blip& blip = *target->blip;
            if (state.onWaypoint)
            {
                return Card{blip.name, DistrictName(state, blip.x, blip.y), wayLength};
            }
            const game_info::Player player = game_info::FindPlayer();
            return Card{blip.name, DistrictName(state, blip.x, blip.y),
                        game_info::Distance(std::hypot(blip.x - player.x, blip.y - player.y))};
        }

        // What the player should know about the flat map.
        std::optional<Notice> Explain(const State& state)
        {
            static constexpr Text kMaking{"The 3D map is being made", "La carte 3D est en préparation",
                                          "Die 3D-Karte wird erstellt", "La mappa 3D è in preparazione",
                                          "El mapa 3D se está creando", "3D-карта готується", "3D-карта готовится",
                                          "O mapa 3D está sendo criado", "3B harita oluşturuluyor"};
            static constexpr Text kMeanwhile{
                "You can go on playing. Until then, this is the game's flat map.",
                "Vous pouvez continuer à jouer. En attendant, voici la carte plate du jeu.",
                "Du kannst weiterspielen. Bis dahin siehst du die flache Karte des Spiels.",
                "Puoi continuare a giocare. Nel frattempo, questa è la mappa piatta del gioco.",
                "Puedes seguir jugando. Mientras tanto, este es el mapa plano del juego.",
                "Можна грати далі. А поки що це плоска мапа самої гри.",
                "Можно играть дальше. А пока что это плоская карта самой игры.",
                "Você pode continuar jogando. Até lá, este é o mapa plano do jogo.",
                "Oynamaya devam edebilirsiniz. Hazır olana kadar oyunun düz haritası gösterilir."};
            static constexpr Text kMissing{"There is no 3D map", "Pas de carte 3D", "Es gibt keine 3D-Karte",
                                           "Nessuna mappa 3D", "No hay mapa 3D", "3D-карти немає", "3D-карты нет",
                                           "Não há mapa 3D", "3B harita yok"};
            static constexpr Text kMemory{
                "The game has too little memory left to make it. It tries again at the next start.",
                "Il reste trop peu de mémoire au jeu pour la créer. Nouvel essai au prochain démarrage.",
                "Dem Spiel fehlt der Speicher dafür. Beim nächsten Start versucht es die Mod noch einmal.",
                "Il gioco ha troppa poca memoria per crearla. Nuovo tentativo al prossimo avvio.",
                "Al juego le queda poca memoria para crearlo. Lo intentará de nuevo en el próximo inicio.",
                "Грі бракує пам'яті, щоб її зробити. Наступного запуску мод спробує ще раз.",
                "Игре не хватает памяти, чтобы её сделать. При следующем запуске мод попробует ещё раз.",
                "Falta memória ao jogo para criá-lo. O mod tentará de novo na próxima vez que o jogo abrir.",
                "Oyunda bunu oluşturmak için yeterli bellek kalmadı. Bir sonraki açılışta tekrar denenecek."};
            static constexpr Text kTooOften{
                "The game ended several times while it was being made. ParallaxHUD.log says how to try again.",
                "Le jeu s'est fermé plusieurs fois pendant sa création. ParallaxHUD.log explique comment réessayer.",
                "Das Spiel hat sich dabei mehrmals beendet. In ParallaxHUD.log steht, wie es noch einmal geht.",
                "Il gioco si è chiuso più volte durante la creazione. ParallaxHUD.log spiega come riprovare.",
                "El juego se cerró varias veces mientras se creaba. ParallaxHUD.log explica cómo volver a intentarlo.",
                "Гра кілька разів закрилася, поки мапа готувалася. Як спробувати ще раз, написано в ParallaxHUD.log.",
                "Игра несколько раз закрылась, пока карта готовилась. Как попробовать ещё раз, написано в ParallaxHUD.log.",
                "O jogo fechou várias vezes durante a criação. O ParallaxHUD.log diz como tentar de novo.",
                "Harita oluşturulurken oyun birkaç kez kapandı. Tekrar denemek için ParallaxHUD.log dosyasına bakın."};
            static constexpr Text kOther{
                "It couldn't be made. The reason is in ParallaxHUD.log.",
                "Impossible de la créer. La raison est dans ParallaxHUD.log.",
                "Sie konnte nicht erstellt werden. Der Grund steht in ParallaxHUD.log.",
                "Non è stato possibile crearla. Il motivo è in ParallaxHUD.log.",
                "No se ha podido crear. El motivo está en ParallaxHUD.log.",
                "Її не вдалося зробити. Причина записана в ParallaxHUD.log.",
                "Её не удалось сделать. Причина записана в ParallaxHUD.log.",
                "Não foi possível criá-lo. O motivo está no ParallaxHUD.log.",
                "Oluşturulamadı. Ayrıntılar ParallaxHUD.log dosyasında."};

            if (!state.scene->isFlat)
            {
                return std::nullopt;
            }
            const map_baking::Failure failure = state.failed ? map_baking::Failure::Other : map_baking::WhyNot();
            switch (failure)
            {
            case map_baking::Failure::None:
                break;
            case map_baking::Failure::Memory:
                return Notice{kMissing, kMemory, std::nullopt};
            case map_baking::Failure::TooOften:
                return Notice{kMissing, kTooOften, std::nullopt};
            case map_baking::Failure::Other:
                return Notice{kMissing, kOther, std::nullopt};
            }
            return Notice{kMaking, kMeanwhile, map_baking::Progress().value_or(map_baking::SceneFile() ? 1.0f : 0.0f)};
        }

        // --- The frame limiter ----------------------------------------------------------------------

        // With the limiter on, the game stops at 25 or 30 frames per second in its menus too, which is too few for
        // a moving map. The world stands still meanwhile, so more frames can't break anything. The player's
        // setting has to come back before the menu closes, because the game saves its settings then.
        void LiftFrameLimiter(State& state)
        {
            state.savedLimiter = FrontEndMenuManager.m_bPrefsVsync; // the name in plugin-sdk is wrong
            FrontEndMenuManager.m_bPrefsVsync = false;
        }

        void RestoreFrameLimiter(State& state)
        {
            if (state.savedLimiter)
            {
                FrontEndMenuManager.m_bPrefsVsync = *state.savedLimiter;
                state.savedLimiter.reset();
            }
        }

        // Other mods have limiters of their own for the menus. Windowed Mode 2.0 waits after every frame while the
        // menu is open, for 30 frames per second unless its settings say something else. So while the frame with the
        // map goes to the screen, the game says that no menu is open.
        //
        // The game's own limiter has to be back at that moment. The game also takes this setting for VSync, and in full
        // screen it restarts Direct3D as soon as it changes. That takes time, and Proper Shaders doesn't survive it: the
        // game crashes or its picture stays black. Only the wait of the game's main loop should see the limiter off.
        auto& ShowFrameEvent()
        {
            // The call of RsCameraShowRaster in Idle. A local static for the same reason as in Current().
            static plugin::CdeclEvent<plugin::AddressList<0x53EC01, plugin::H_CALL>, plugin::PRIORITY_AFTER,
                                      plugin::ArgPickNone, RwCamera*(RwCamera*)>
                event;
            return event;
        }

        void BeforeShowFrame()
        {
            State& state = Current();
            if (state.savedLimiter)
            {
                FrontEndMenuManager.m_bPrefsVsync = *state.savedLimiter;
            }
            // SA-MP would show its chat over the map as soon as no menu is open.
            if (state.open && FrontEndMenuManager.m_bMenuActive && !multiplayer::IsActive())
            {
                state.menuHidden = true;
                FrontEndMenuManager.m_bMenuActive = false;
            }
        }

        void AfterShowFrame()
        {
            State& state = Current();
            if (state.savedLimiter)
            {
                FrontEndMenuManager.m_bPrefsVsync = false;
            }
            if (state.menuHidden)
            {
                state.menuHidden = false;
                FrontEndMenuManager.m_bMenuActive = true;
            }
        }

        // One line for every time the map was open, so that a log from another PC tells how smooth it was.
        void LogClosed(const State& state)
        {
            const float seconds = SecondsBetween(state.openedAt, Clock::now());
            log::Info("Map closed after {:.0f} s, {:.0f} frames per second, {:.1f} ms on the video card", seconds,
                      static_cast<float>(state.frames) / std::max(seconds, 0.001f), state.renderer.GpuMilliseconds());
        }
    }

    void Install()
    {
        map_icons::Install();
        ShowFrameEvent().before += [] { Guarded("drawing the map", &BeforeShowFrame); };
        ShowFrameEvent().after += [] { Guarded("drawing the map", &AfterShowFrame); };
        plugin::Events::d3dLostEvent += []
        {
            State& state = Current();
            if (state.open)
            {
                log::Info("Map: Direct3D restarts while the map is open");
            }
            state.renderer.ReleaseVideoMemory();
        };
        game_loop::BeforeExit("freeing the map", []
        {
            State& state = Current();
            state.open = false;
            state.renderer.ReleaseVideoMemory();
            state.scene.reset();
        });
    }

    bool Open()
    {
        State& state = Current();
        if (!HasScene())
        {
            return false;
        }
        const Clock::time_point begin = Clock::now();
        const game_info::Player player = game_info::FindPlayer();
        ChooseView(state);
        if (game_info::MarksHidden())
        {
            // The stock map opens in the middle then, because the player's place would tell nothing.
            state.motion.JumpTo(0.0f, 0.0f, map::kFarthest, state.scene->heights);
        }
        else
        {
            state.motion.JumpTo(player.x, player.y, kOpeningDistance, state.scene->heights);
        }
        state.renderer.LimitHeight(mod_settings::MapHeight());
        state.open = true;
        state.mouseX = std::clamp(FrontEndMenuManager.m_nMouseTempPosX, 0, static_cast<int>(SCREEN_WIDTH));
        state.mouseY = std::clamp(FrontEndMenuManager.m_nMouseTempPosY, 0, static_cast<int>(SCREEN_HEIGHT));
        state.mousePoints = false;
        state.press.reset();
        state.scrolled = 0.0f;
        ReadContents(state);
        state.openedAt = state.drawnAt = Clock::now();
        state.frameSeconds = 0.0f;
        state.frames = 0;
        LiftFrameLimiter(state);
        map_tools::Reset();
        input::Consume(); // the key that opened the map must not act on it
        log::Info("Map opened in {:.1f} ms", SecondsBetween(begin, Clock::now()) * 1000.0f);
        return true;
    }

    void Close()
    {
        State& state = Current();
        if (!state.open)
        {
            return;
        }
        state.open = false;
#if defined(DEBUG)
        bug_report::Cancel();
#endif
        RestoreFrameLimiter(state);
        LogClosed(state); // before the renderer forgets what it has measured
        state.renderer.ReleaseVideoMemory();
    }

    bool IsOpen()
    {
        return Current().open;
    }

    bool IsFlat()
    {
        const State& state = Current();
        return state.scene && state.scene->isFlat;
    }

    const map::Scene* SharedScene()
    {
        // Not the flat one: it knows no roads, and the 3D map takes its place later.
        const State& state = Current();
        const bool ready = (state.scene && !state.scene->isFlat) || (!state.failed && map_baking::SceneFile());
        return ready && HasScene() && !state.scene->isFlat ? &*state.scene : nullptr;
    }

    bool TakesAllKeys()
    {
#if defined(DEBUG)
        return Current().open && bug_report::IsOpen();
#else
        return false;
#endif
    }

    bool GoBack()
    {
        State& state = Current();
        return state.open && LeaveList(state);
    }

    void HandleInput()
    {
        State& state = Current();
        if (!state.open)
        {
            return;
        }
#if defined(DEBUG)
        if (bug_report::IsOpen())
        {
            bug_report::HandleInput();
            return;
        }
        map_tools::HandleInput();
#endif
        HandleControls(state);
    }

    void Draw()
    {
        State& state = Current();
        IDirect3DDevice9* device = Device();
        if (!state.open || !device)
        {
            return;
        }

        ReplaceFlatMap(state);
        const Clock::time_point now = Clock::now();
        state.frameSeconds = std::clamp(SecondsBetween(state.drawnAt, now), 0.0001f, 0.1f);
        state.drawnAt = now;
        ++state.frames;
        state.motion.Update(state.frameSeconds, state.scene->heights);

        const map::Camera camera = map::MakeCamera(state.motion.Current(), state.motion.Ground(), Aspect(),
                                                   state.scene->heights);
        const map::Vector place = PlaceUnderCursor(state);
        const District* district = DistrictAt(state, place);
        state.overlay.ShowBorder(district);
        FollowWaypoint(state);
        state.overlay.Update();
        state.renderer.Draw(device, *state.scene, state.overlay.Get(), camera);
        [[maybe_unused]] const Clock::time_point sceneDrawn = Clock::now();

        const render::Canvas canvas(SCREEN_WIDTH, SCREEN_HEIGHT);
        render::Painter painter(canvas);
        const Projection projection(camera, canvas);

        const map::ScreenPoint ring = Cursor(state);
        render::Vec2 cursor{(ring.x * 0.5f + 0.5f) * canvas.Width(), (0.5f - ring.y * 0.5f) * canvas.Height()};
        const std::optional<PlayerMark> player = MarkPlayer(projection);
        std::optional<render::Vec2> waypoint = MarkWaypoint(state, projection);
        // At a mark the waypoint is a ring around its icon instead of a pin.
        const bool atMark = state.goal && state.marks.At(state.goal->x, state.goal->y);
        state.onWaypoint = waypoint && !atMark && IsOnWaypoint(cursor, *waypoint);
        // The player and the waypoint lie on top of the marks. While the mouse drags the map, it points at nothing.
        const bool covered = state.onWaypoint || (player && IsOnPlayer(cursor, player->position));
        const bool dragged = state.press && state.press->held;
        state.marks.Filter([&](const blips::Blip& blip) { return state.index.Shows(blip); });
        state.marks.Choose(ChosenPlace(state));
        state.marks.Update(projection, covered || dragged ? std::nullopt : std::optional(cursor), state.texts,
                           state.frameSeconds);
        const std::optional<MapMarks::Target> pointed = state.marks.Pointed();
        std::optional<render::Vec2> waypointRing;
        if (const auto mark = state.goal ? state.marks.At(state.goal->x, state.goal->y) : std::nullopt)
        {
            waypoint.reset();
            waypointRing = mark->center;
            state.onWaypoint = pointed && pointed->blip == mark->blip;
        }
        const std::optional<Card> card = DescribeTarget(state);
        // The ring closes around what it points at.
        if (pointed)
        {
            cursor = pointed->center;
        }
        else if (state.onWaypoint)
        {
            cursor = WaypointCenter(*waypoint);
        }
        std::vector<Prompt> prompts = Prompts(state);
#if defined(DEBUG)
        if (bug_report::IsWriting())
        {
            prompts.clear();
        }
#endif
        const View view{
            .time = game_info::Time(),
            .money = game_info::Money(),
            .place = district ? district->name : std::string(),
            .card = card,
            .player = player,
            .waypoint = waypoint,
            .waypointRing = waypointRing,
            .cursor = cursor,
            .pointer = MouseOnIndex(state) || MouseOnBar(state) ? std::optional(MouseOnCanvas(state)) : std::nullopt,
            .prompts = prompts,
            .notice = Explain(state),
            .indexOpened = state.index.Opened(),
            .indexWidth = MapIndex::kPanelWidth,
        };

        state.texts.clear();
        AddTexts(painter, view, state.texts);
        std::vector<render::Rect> taken{state.index.Area()};
        AddFrameAreas(painter, view, taken);
        std::vector<render::Rect> icons;
        state.marks.AddAreas(icons);
        state.names.Update(projection, painter, taken, icons, state.frameSeconds);
        state.names.Draw(painter);
        state.marks.Draw(painter, state.lastCamera == camera.combined);
        state.lastCamera = camera.combined;
        DrawPlaces(painter, view);
        DrawFrame(painter, view);
        state.index.Draw(painter, state.frameSeconds);
        DrawPointer(painter, view);

#if defined(DEBUG)
        map_tools::CountFrame(state.motion.Current(), state.renderer,
                              {.frame = state.frameSeconds,
                               .scene = SecondsBetween(now, sceneDrawn),
                               .contents = SecondsBetween(sceneDrawn, Clock::now())});
        map_tools::DrawPanel(painter, state.motion.Current(), state.renderer);
        const render::Vec2 pointer{(ring.x * 0.5f + 0.5f) * canvas.Width(), (0.5f - ring.y * 0.5f) * canvas.Height()};
        bug_report::Draw(painter, {.place = place,
                                   .cursor = pointer,
                                   .view = state.motion.Current(),
                                   .flat = state.motion.IsFlat(),
                                   .district = state.districts.NameAt(place.x, place.y),
                                   .mark = pointed ? pointed->blip->name : std::string()});
#endif
    }
}
