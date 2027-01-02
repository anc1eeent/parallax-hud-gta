#include "games/sa/Loading.h"

#include <plugin.h>
#include <safetyhook.hpp>
#include <CDraw.h>
#include <CLoadingScreen.h>
#include <CMenuManager.h>
#include <CPlayerPed.h>
#include <CScene.h>
#include <RenderWare.h>
#include <common.h>
#include <extensions/Screen.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/Guard.h"
#include "core/Log.h"
#include "core/render/Canvas.h"
#include "core/render/Color.h"
#include "core/render/Image.h"
#include "core/render/Pixels.h"
#include "games/sa/FrameCapture.h"
#include "games/sa/GameLoop.h"
#include "games/sa/Hooks.h"
#include "games/sa/LoadScreen.h"
#include "games/sa/LoadingView.h"
#include "games/sa/Localization.h"
#include "games/sa/Missions.h"
#include "games/sa/Panorama.h"
#include "games/sa/SavePictures.h"
#include "games/sa/Scenes.h"
#include "games/sa/ScreenBackground.h"
#include "games/sa/StartupLoad.h"

namespace parallax::sa::loading
{
    namespace
    {
        using Clock = std::chrono::steady_clock;
        using localization::Text;
        using localization::Tr;
        using render::Painter;
        using render::Rect;

        // bool CStreaming::ProcessLoadingChannel(int): takes what has been read from the disk. It is called for every piece.
        constexpr std::uintptr_t kProcessLoadingChannel = 0x40E170;
        // void CLoadingScreen::NewChunkLoaded(): a step of the loading that only happens for the first world.
        constexpr std::uintptr_t kNewChunkLoaded = 0x590D00;
        // void CMenuManager::MessageScreen(const char* key, bool black, bool isDrawing): a text on black. While a save loads,
        // the game never shows the frame with it.
        constexpr std::uintptr_t kMessageScreen = 0x579330;
        // RwCamera* RsCameraShowRaster(RwCamera*): puts the finished frame on the screen.
        constexpr std::uintptr_t kShowFrame = 0x619440;
        // void DefinedState2d(): what the game sets before it draws its own loading screen.
        constexpr std::uintptr_t kPrepareDrawing = 0x734750;

        constexpr int kChunksOfFirstWorld = 140; // the game counts to it (see CLoadingScreen::NewChunkLoaded)

        constexpr float kArriveMs = 350.0f;
        // After the loading the screen is black for a while, and then the game fades the world in. The loading screen fades
        // out together with that, but not faster than in this time.
        constexpr float kLeaveMs = 500.0f;
        // The game's fade takes three seconds. When this much of its black is left, the loading screen is gone.
        constexpr float kGoneAt = 0.4f;
        // The first frames may come before the black, so they don't count.
        constexpr float kSettleMs = 250.0f;
        // A mod may start the game without the black, or never end it.
        constexpr float kLongestBlackMs = 15000.0f;

        // Drawing a frame waits for the screen, and the loading waits for it too. So only a small part of the time goes there.
        constexpr float kShortestPauseMs = 33.0f;
        constexpr float kPausePerCost = 9.0f;

        // --- State ------------------------------------------------------------------------------------------

        enum class Phase
        {
            Menu,  // the game still runs the menu, or the last frame of it
            World, // the game loads and doesn't draw
            Black, // the world is there, and the game holds it behind black
        };

        struct State
        {
            Arrival arrival = Arrival::Soft;
            Phase phase = Phase::Menu;
            Clock::time_point since;
            Clock::time_point phaseSince;

            std::string place;
            std::string title;
            std::string text;

            std::optional<startup::SaveSlot> save;
            bool wantsPicture = false; // of the world on the screen
            std::unique_ptr<render::Image> picture;

            // How far it is, from 0 to 1. The steps of one stage share a part of the line.
            float reached = 0.0f;
            float from = 0.0f;
            float to = 1.0f;
            float shown = 0.0f; // follows, so that the line doesn't jump
            bool isFirstWorld = false; // made from nothing, without a world before it
            int chunks = 0;
            int allChunks = kChunksOfFirstWorld;

            float opacity = 1.0f;
            Clock::time_point drawnAt;
            Clock::time_point nextFrameAt;

            int frames = 0; // only for the log
            float framesMs = 0.0f;
            float worldMs = 0.0f;
        };

        // A function-local static, constructed on first use (see Log.cpp for why).
        std::optional<State>& Current()
        {
            static std::optional<State> state;
            return state;
        }

        float MillisecondsSince(Clock::time_point time)
        {
            return std::chrono::duration<float, std::milli>(Clock::now() - time).count();
        }

        void Enter(Phase phase)
        {
            Current()->phase = phase;
            Current()->phaseSince = Clock::now();
        }

        // `share` of the current stage is done. The line never goes back.
        void Reach(float share)
        {
            State& state = *Current();
            const float reached = state.from + (state.to - state.from) * std::clamp(share, 0.0f, 1.0f);
            state.reached = std::max(state.reached, reached);
        }

        void BeginStage(float from, float to)
        {
            State& state = *Current();
            state.from = std::max(from, state.reached);
            state.to = std::max(to, state.from);
            Reach(0.0f);
        }

        // --- Drawing ----------------------------------------------------------------------------------------

        void DrawPicture(Painter& painter, const State& state, float opacity)
        {
            const Rect screen{0.0f, 0.0f, painter.GetCanvas().Width(), painter.GetCanvas().Height()};
            if (state.picture)
            {
                painter.DrawImage(screen, *state.picture, render::colors::kWhite.Faded(opacity));
            }
            else if (state.save && save_pictures::Has(*state.save))
            {
                save_pictures::Draw(painter, {0.0f, 0.0f}, screen.Width(), *state.save, opacity);
            }
            else
            {
                screen_background::Draw(painter, opacity);
            }
        }

        void Draw(Painter& painter)
        {
            State& state = *Current();
            const bool isArriving = state.phase == Phase::Menu && state.arrival == Arrival::Soft;
            const float opacity = state.opacity * (isArriving ? std::min(1.0f, MillisecondsSince(state.since) / kArriveMs) : 1.0f);

            constexpr float kFollowMs = 140.0f;
            state.shown = std::lerp(state.reached, state.shown, std::exp(-MillisecondsSince(state.drawnAt) / kFollowMs));
            state.drawnAt = Clock::now();

            DrawPicture(painter, state, opacity);
            loading_view::Draw(painter, {.place = state.place,
                                         .title = state.title,
                                         .text = state.text,
                                         .share = state.shown,
                                         .seconds = MillisecondsSince(state.since) / 1000.0f,
                                         .opacity = opacity});
        }

        // A whole frame while the game loads: from clearing nothing to showing it, as the game does for its own loading screen.
        void ShowFrame()
        {
            const auto started = Clock::now();
            RwCamera* camera = Scene.m_pCamera;
            if (!camera || !RwCameraBeginUpdate(camera))
            {
                return; // the window is minimized, for example
            }
            plugin::Call<kPrepareDrawing>();
            {
                const render::Canvas canvas(SCREEN_WIDTH, SCREEN_HEIGHT);
                Painter painter(canvas);
                Draw(painter);
            }
            RwCameraEndUpdate(camera);
            plugin::Call<kShowFrame, RwCamera*>(camera);

            State& state = *Current();
            const float cost = MillisecondsSince(started);
            const float pause = std::max(kShortestPauseMs, cost * kPausePerCost);
            state.nextFrameAt = Clock::now() + std::chrono::microseconds(std::lround(pause * 1000.0f));
            ++state.frames;
            state.framesMs += cost;
        }

        // Mods with effects of their own draw them in every frame that is shown, and they expect a whole world. While the
        // game takes a world apart and loads the next one, the player has no model for a moment, and HeatDistortion.asi
        // then crashes. So the last frame stays on the screen until the new world is there.
        bool CanShowFrame()
        {
            if (Current()->phase != Phase::World || !Current()->isFirstWorld)
            {
                return false;
            }
            const CPlayerPed* player = FindPlayerPed();
            return !player || player->m_pRwObject; // new clothes take the model away for a moment too
        }

        // Called from the functions of the game that load something.
        void Step()
        {
            if (Clock::now() >= Current()->nextFrameAt && CanShowFrame())
            {
                ShowFrame();
            }
        }

        // --- What it shows ----------------------------------------------------------------------------------

        // The panorama behind the start screen shows the town of this save.
        bool PanoramaFits(int slot)
        {
            if (!panorama::IsActive())
            {
                return false;
            }
            const std::optional<int> moved = save_pictures::PanoramaSlot();
            return (moved ? moved : startup::MostRecentSaveSlot()) == slot;
        }

        State& Begin(Arrival arrival)
        {
            State& state = Current().emplace();
            state.arrival = arrival;
            state.since = state.phaseSince = state.drawnAt = Clock::now();
            return state;
        }

        void Appear()
        {
            if (Current()->arrival == Arrival::AtOnce)
            {
                ShowFrame();
            }
        }

        void TakePicture()
        {
            std::optional<State>& state = Current();
            if (!state || !state->wantsPicture)
            {
                return;
            }
            state->wantsPicture = false;
            // Textures are made with sides of 1024 or 2048 pixels and so on, so a little more would take a lot of memory.
            constexpr float kMostWidth = 2048.0f;
            constexpr int kMostHeight = 1080;
            const int height = std::min(kMostHeight, static_cast<int>(kMostWidth * SCREEN_HEIGHT / SCREEN_WIDTH));
            if (std::optional<render::Pixels> frame = CaptureFrame(height))
            {
                state->picture = render::Image::FromPixels("loading picture", std::move(*frame));
            }
        }

        // --- The stages of the loading ----------------------------------------------------------------------

        void End()
        {
            const State& state = *Current();
            log::Info("Loading screen: the world took {:.0f} ms, {} frames of it {:.0f} ms; then {:.0f} ms until it was gone",
                      state.worldMs, state.frames, state.framesMs, MillisecondsSince(state.phaseSince));
            Current().reset();
        }

        void OnFirstWorld()
        {
            if (!Current())
            {
                return;
            }
            Enter(Phase::World);
            Current()->isFirstWorld = true;
            // With a save the game makes its world first and then starts again to load the save.
            constexpr float kPartWithSave = 0.7f;
            BeginStage(0.02f, FrontEndMenuManager.m_bWantToLoad ? kPartWithSave : 0.98f);
            Current()->allChunks = std::max(1, kChunksOfFirstWorld - std::max(0, CLoadingScreen::m_numChunksLoaded));
            ShowFrame();
        }

        void OnRestart()
        {
            if (!Current())
            {
                return;
            }
            if (Current()->phase != Phase::World)
            {
                Enter(Phase::World);
            }
            Current()->isFirstWorld = false;
        }

        void OnWorldReady()
        {
            if (!Current())
            {
                return;
            }
            Current()->worldMs = MillisecondsSince(Current()->phaseSince);
            Current()->to = 1.0f;
            Reach(1.0f);
            Enter(Phase::Black);
        }

        // Follows the game's own fade out of the black. Returns false when nothing of the loading screen is left.
        bool FadeOut()
        {
            State& state = *Current();
            const float elapsed = MillisecondsSince(state.phaseSince);
            const float black = static_cast<float>(CDraw::FadeValue) / 255.0f;
            const bool isOver = (black < 1.0f && elapsed > kSettleMs) || elapsed > kLongestBlackMs;
            if (!isOver)
            {
                return true;
            }
            const float wanted = elapsed > kLongestBlackMs ? 0.0f : std::max(0.0f, (black - kGoneAt) / (1.0f - kGoneAt));
            const float slowest = state.opacity - MillisecondsSince(state.drawnAt) / kLeaveMs;
            state.opacity = std::min(state.opacity, std::max(wanted, slowest));
            return state.opacity > 0.0f;
        }

        // The last thing that is drawn in a frame of the game or of its start menu.
        void DrawOverGame()
        {
            if (!Current())
            {
                return;
            }
            if (Current()->phase == Phase::Black && !FadeOut())
            {
                End();
                return;
            }
            const render::Canvas canvas(SCREEN_WIDTH, SCREEN_HEIGHT);
            Painter painter(canvas);
            Draw(painter);
        }

        // --- Hooks ------------------------------------------------------------------------------------------

        // Hooks are function-local statics, constructed on first use (see Panorama.cpp for why).
        SafetyHookInline& LoadingChannelHook()
        {
            static SafetyHookInline hook;
            return hook;
        }

        SafetyHookInline& NewChunkHook()
        {
            static SafetyHookInline hook;
            return hook;
        }

        SafetyHookInline& MessageHook()
        {
            static SafetyHookInline hook;
            return hook;
        }

        constexpr const char* kDrawing = "drawing the loading screen";

        bool __cdecl ProcessLoadingChannel(int channel)
        {
            const bool result = LoadingChannelHook().ccall<bool>(channel);
            if (Current() && Current()->phase == Phase::World)
            {
                Guarded(kDrawing, &Step);
            }
            return result;
        }

        void __cdecl NewChunkLoaded()
        {
            if (Current() && Current()->phase == Phase::World)
            {
                ++Current()->chunks;
                Reach(static_cast<float>(Current()->chunks) / static_cast<float>(Current()->allChunks));
                Guarded(kDrawing, &Step);
            }
            NewChunkHook().ccall<void>(); // the game's own loading screen; it has ended when ours is up
        }

        // "Loading the save" at first. Any other message says that the save can't be used, and the game then starts a new
        // one.
        void ShowMessage(const char* key)
        {
            if (std::string_view(key) != "FELD_WR")
            {
                static constexpr Text kFailed{
                    "The game couldn't load this save, so a new game starts. The file may be damaged.",
                    "Le jeu n'a pas pu charger cette sauvegarde\u00A0: une nouvelle partie commence. Le fichier est peut-être endommagé.",
                    "Das Spiel konnte diesen Spielstand nicht laden und beginnt neu. Die Datei ist vielleicht beschädigt.",
                    "Il gioco non ha potuto caricare questo salvataggio e inizia una nuova partita. Il file potrebbe essere "
                    "danneggiato.",
                    "El juego no ha podido cargar esta partida y empieza una nueva. Puede que el archivo esté dañado.",
                    "Гра не змогла завантажити це збереження й починає нову гру. Можливо, файл пошкоджено.",
                    "Игра не смогла загрузить это сохранение и начинает новую игру. Возможно, файл повреждён.",
                    "O jogo não conseguiu carregar este jogo salvo e começa um novo. O arquivo pode estar danificado.",
                    "Oyun bu kaydı yükleyemedi, yeni bir oyun başlatılıyor. Dosya bozulmuş olabilir."};
                if (Current()->text != Tr(kFailed))
                {
                    log::Error("The game couldn't load the save ({}), so it starts a new game", key);
                    Current()->text = Tr(kFailed);
                }
            }
            Step();
        }

        void __fastcall MessageScreen(CMenuManager* menu, void*, const char* key, bool black, bool isDrawing)
        {
            if (!Current() || Current()->phase != Phase::World)
            {
                MessageHook().thiscall<void>(menu, key, black, isDrawing);
                return;
            }
            Guarded(kDrawing, [key] { ShowMessage(key); });
        }
    }

    void Install()
    {
        const bool isStepped = hooks::Create(LoadingChannelHook(), kProcessLoadingChannel,
                                             reinterpret_cast<void*>(&ProcessLoadingChannel),
                                             "CStreaming::ProcessLoadingChannel");
        const bool isCounted = hooks::Create(NewChunkHook(), kNewChunkLoaded, reinterpret_cast<void*>(&NewChunkLoaded),
                                             "CLoadingScreen::NewChunkLoaded");
        const bool isTold = hooks::Create(MessageHook(), kMessageScreen, reinterpret_cast<void*>(&MessageScreen),
                                          "CMenuManager::MessageScreen");
        if (!isStepped || !isCounted || !isTold)
        {
            log::Warning("The loading screen moves less than it should");
        }

        // After the world and its post effects, before the HUD and the mod's screens.
        plugin::Events::renderEffectsEvent += [] { Guarded("taking a picture for the loading screen", &TakePicture); };
        plugin::Events::drawAfterFadeEvent += [] { Guarded("drawing the loading screen", &DrawOverGame); };

        plugin::Events::initGameEvent.before += [] { Guarded("preparing the loading screen", &OnFirstWorld); };
        plugin::Events::initGameEvent.after += []
        {
            if (!FrontEndMenuManager.m_bWantToLoad) // otherwise the save comes next
            {
                Guarded("ending the loading screen", &OnWorldReady);
            }
        };
        plugin::Events::reInitGameEvent.before += [] { Guarded("preparing the loading screen", &OnRestart); };
        plugin::Events::reInitGameEvent.after += [] { Guarded("ending the loading screen", &OnWorldReady); };

        // The texture belongs to RenderWare and must be freed before it shuts down.
        game_loop::BeforeExit("freeing the loading screen", [] { Current().reset(); });
    }

    void ShowSave(int slot, Arrival arrival)
    {
        State& state = Begin(arrival);
        const std::vector<startup::SaveSlot>& saves = startup::Saves();
        const auto save = std::ranges::find(saves, slot, &startup::SaveSlot::slot);
        if (save != saves.end())
        {
            state.save = *save;
        }
        if (state.save && state.save->info)
        {
            const save::Info& info = *state.save->info;
            state.place = localization::Capitals(load_screen::PlaceAndTime(info));
            state.text = missions::Summary(info.name);
        }
        state.title = localization::Capitals(load_screen::Name(state.save.value_or(startup::SaveSlot{slot, {}})));
        state.wantsPicture = PanoramaFits(slot);
        Appear();
    }

    void ShowNewGame(Arrival arrival)
    {
        static constexpr Text kPlace{localization::Same("LOS SANTOS  ·  1992", "ЛОС-САНТОС  ·  1992", "ЛОС-САНТОС  ·  1992")};
        State& state = Begin(arrival);
        const missions::Mission first = missions::First();
        state.place = Tr(kPlace);
        state.title = localization::Capitals(first.name);
        state.text = first.summary;
        state.wantsPicture = panorama::IsActive() && panorama::Current().scene.city == scenes::City::LosSantos;
        Appear();
    }

    void ShowPanorama(Arrival arrival)
    {
        static constexpr Text kTitle{"LOADING", "CHARGEMENT", "LADEN", "CARICAMENTO", "CARGANDO", "ЗАВАНТАЖЕННЯ", "ЗАГРУЗКА",
                                     "CARREGANDO", "YÜKLENİYOR"};
        static constexpr Text kText{"The world behind the start screen.", "Le monde derrière l'écran d'accueil.",
                                    "Die Welt hinter dem Startbildschirm.", "Il mondo dietro la schermata iniziale.",
                                    "El mundo detrás de la pantalla de inicio.", "Світ за стартовим екраном.",
                                    "Мир за стартовым экраном.", "O mundo por trás da tela inicial.",
                                    "Başlangıç ekranının arkasındaki dünya."};
        State& state = Begin(arrival);
        state.title = Tr(kTitle);
        state.text = Tr(kText);
        Appear();
    }

    void Cancel()
    {
        Current().reset();
    }

    bool IsActive()
    {
        return Current().has_value();
    }
}
