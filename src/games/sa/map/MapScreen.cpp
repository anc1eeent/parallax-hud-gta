#include "games/sa/map/MapScreen.h"

// <d3d9.h> brings in <windows.h>, whose min and max macros would break std::min and std::max.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX

#include <plugin.h>
#include <CMenuManager.h>
#include <CPad.h>
#include <RenderWare.h>
#include <extensions/Screen.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <optional>
#include <system_error>
#include <vector>

#include "core/Input.h"
#include "core/Log.h"
#include "core/Module.h"
#include "core/map/Camera.h"
#include "core/map/Renderer.h"
#include "core/map/Scene.h"
#include "core/render/Canvas.h"
#include "core/render/Color.h"
#include "core/render/Painter.h"
#include "games/sa/Localization.h"
#include "games/sa/Widgets.h"
#include "games/sa/map/GameInfo.h"
#include "games/sa/map/MapTools.h"
#include "games/sa/map/MapView.h"

namespace parallax::sa::map_screen
{
    namespace
    {
        using Clock = std::chrono::steady_clock;
        using localization::Text;
        using widgets::Prompt;

        // How far the camera is from the player when the map opens.
        constexpr float kOpeningDistance = 1500.0f;
        constexpr float kFadeInSeconds = 0.18f;

        // Per second, while a key is held.
        constexpr float kZoomSpeed = 1.6f;
        constexpr float kMoveSpeed = 0.7f; // parts of the camera's distance
        constexpr float kTurnSpeed = 1.4f; // radians
        // One notch of the mouse wheel.
        constexpr float kZoomPerNotch = 0.22f;

        // What the map fades in from: the shade of the pause menu.
        constexpr render::Color kShade = render::Color::FromHex(0x16201A);

        struct State
        {
            std::optional<map::Scene> scene;
            bool failed = false; // the scene file is there but can't be used
            bool open = false;
            map::Renderer renderer;
            map::CameraMotion motion;
            Clock::time_point openedAt;
            Clock::time_point drawnAt;
            float frameSeconds = 0.0f;
            // The player's own Frame Limiter setting while the map keeps the limiter off.
            std::optional<bool> savedLimiter;
        };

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

        // Debug builds take the scene that the research scripts have made. Release builds look next to the mod.
        std::filesystem::path SceneFile()
        {
#if defined(PARALLAX_DEV_ASSETS)
            const std::filesystem::path research =
                std::filesystem::path(PARALLAX_DEV_ASSETS).parent_path() / "bin" / "research" / "map-scene.bin";
            if (std::filesystem::exists(research))
            {
                return research;
            }
#endif
            return AssetDirectory() / "map-scene.bin";
        }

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

        // The scene is read when the map opens for the first time and stays in memory.
        bool HasScene()
        {
            State& state = Current();
            if (state.scene)
            {
                return true;
            }
            IDirect3DDevice9* device = Device();
            if (state.failed || !device)
            {
                return false;
            }
            const std::filesystem::path file = SceneFile();
            std::error_code error;
            if (!std::filesystem::exists(file, error))
            {
                log::Info("Map: there is no scene file, so the stock map opens");
                return false;
            }
            state.scene = map::LoadScene(device, file);
            state.failed = !state.scene;
            if (state.scene)
            {
                LogVideoCard(device);
            }
            return state.scene.has_value();
        }

        // --- Keys -----------------------------------------------------------------------------------

        // 1, -1 or 0: which of two directions is held down.
        float Direction(bool forward, bool backward)
        {
            return (forward ? 1.0f : 0.0f) - (backward ? 1.0f : 0.0f);
        }

        void HandleKeyboard(State& state)
        {
            const float seconds = state.frameSeconds;
            const float away = Direction(input::IsDown(VK_SUBTRACT) || input::IsDown(VK_OEM_MINUS) || input::IsDown(VK_NEXT),
                                         input::IsDown(VK_ADD) || input::IsDown(VK_OEM_PLUS) || input::IsDown(VK_PRIOR));
            const float right = Direction(input::IsDown('D') || input::IsDown(VK_RIGHT),
                                          input::IsDown('A') || input::IsDown(VK_LEFT));
            const float up = Direction(input::IsDown('W') || input::IsDown(VK_UP),
                                       input::IsDown('S') || input::IsDown(VK_DOWN));
            const float step = state.motion.Target().distance * kMoveSpeed * seconds;
            state.motion.Zoom(away * kZoomSpeed * seconds);
            state.motion.Pan(right * step, up * step);
            state.motion.Turn(Direction(input::IsDown('E'), input::IsDown('Q')) * kTurnSpeed * seconds);

            if (input::Pressed('T'))
            {
                state.motion.SetFlat(!state.motion.IsFlat());
            }
            if (input::Pressed(VK_HOME))
            {
                state.motion.FlyTo(0.0f, 0.0f, map::kFarthest);
            }
        }

        void HandleWheel(State& state)
        {
            const CMouseControllerState& mouse = CPad::NewMouseControllerState;
            state.motion.Zoom(Direction(mouse.wheelDown != 0, mouse.wheelUp != 0) * kZoomPerNotch);
        }

        // --- What the screen shows ------------------------------------------------------------------

        std::vector<Prompt> Prompts(const State& state)
        {
            static constexpr Text kFlatView{"2D VIEW", "VUE 2D", "2D-ANSICHT", "VISTA 2D", "VISTA 2D"};
            static constexpr Text kSpaceView{"3D VIEW", "VUE 3D", "3D-ANSICHT", "VISTA 3D", "VISTA 3D"};
            static constexpr Text kTurn{"ROTATE", "PIVOTER", "DREHEN", "RUOTA", "GIRAR"};
            static constexpr Text kBack{"BACK", "RETOUR", "ZURÜCK", "INDIETRO", "ATRÁS"};

            const bool flat = state.motion.IsFlat();
            std::vector<Prompt> prompts;
            prompts.push_back({flat ? kSpaceView : kFlatView, "T"});
            prompts.push_back({kTurn, "Q / E"});
            prompts.push_back({kBack, "BACKSPACE"});
            return prompts;
        }

        // Where a point of the world is on the canvas; nothing if it is out of view.
        std::optional<render::Vec2> ToCanvas(const map::Camera& camera, const render::Canvas& canvas, float x, float y, float z)
        {
            const auto [sx, sy, sz, w] = map::Project(camera, x, y, z);
            if (w <= 0.0f || std::abs(sx) > w || std::abs(sy) > w)
            {
                return std::nullopt;
            }
            return render::Vec2{(sx / w * 0.5f + 0.5f) * canvas.Width(), (0.5f - sy / w * 0.5f) * canvas.Height()};
        }

        std::optional<PlayerMark> MarkPlayer(const map::Camera& camera, const render::Canvas& canvas)
        {
            if (game_info::MarksHidden())
            {
                return std::nullopt;
            }
            const game_info::Player player = game_info::FindPlayer();
            const std::optional<render::Vec2> position = ToCanvas(camera, canvas, player.x, player.y, player.z);
            // The arrow lies on the ground, so its direction on the screen follows from a second point ahead.
            constexpr float kAhead = 20.0f;
            const auto [ax, ay, az, aw] = map::Project(camera, player.x - std::sin(player.heading) * kAhead,
                                                       player.y + std::cos(player.heading) * kAhead, player.z);
            if (!position || aw <= 0.0f)
            {
                return std::nullopt;
            }
            const float dx = (ax / aw * 0.5f + 0.5f) * canvas.Width() - position->x;
            const float dy = (0.5f - ay / aw * 0.5f) * canvas.Height() - position->y;
            return PlayerMark{*position, std::atan2(dx, -dy)};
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
    }

    void Install()
    {
        plugin::Events::d3dLostEvent += [] { Current().renderer.ReleaseVideoMemory(); };
        plugin::Events::shutdownRwEvent += []
        {
            State& state = Current();
            state.open = false;
            state.renderer.ReleaseVideoMemory();
            state.scene.reset();
        };
    }

    bool Open()
    {
        State& state = Current();
        if (!HasScene())
        {
            return false;
        }
        if (game_info::MarksHidden())
        {
            // The stock map opens in the middle then, because the player's place would tell nothing.
            state.motion.JumpTo(0.0f, 0.0f, map::kFarthest, state.scene->heights);
        }
        else
        {
            const game_info::Player player = game_info::FindPlayer();
            state.motion.JumpTo(player.x, player.y, kOpeningDistance, state.scene->heights);
        }
        state.open = true;
        state.openedAt = state.drawnAt = Clock::now();
        state.frameSeconds = 0.0f;
        LiftFrameLimiter(state);
        map_tools::Reset();
        input::Consume(); // the key that opened the map must not act on it
        log::Info("Map opened");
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
        RestoreFrameLimiter(state);
        state.renderer.ReleaseVideoMemory();
        log::Info("Map closed");
    }

    bool IsOpen()
    {
        return Current().open;
    }

    void HandleInput()
    {
        State& state = Current();
        if (!state.open)
        {
            return;
        }
        HandleKeyboard(state);
        HandleWheel(state);
#if defined(DEBUG)
        map_tools::HandleInput(state.motion.Current());
#endif
    }

    void Draw()
    {
        State& state = Current();
        IDirect3DDevice9* device = Device();
        if (!state.open || !device)
        {
            return;
        }

        const Clock::time_point now = Clock::now();
        state.frameSeconds = std::clamp(SecondsBetween(state.drawnAt, now), 0.0001f, 0.1f);
        state.drawnAt = now;
        state.motion.Update(state.frameSeconds, state.scene->heights);

        const map::Camera camera = map::MakeCamera(state.motion.Current(), state.motion.Ground(),
                                                   SCREEN_WIDTH / SCREEN_HEIGHT, state.scene->heights);
        state.renderer.Draw(device, *state.scene, camera);
        const float mapSeconds = SecondsBetween(now, Clock::now());

        const render::Canvas canvas(SCREEN_WIDTH, SCREEN_HEIGHT);
        render::Painter painter(canvas);

        const map::View& place = state.motion.Current();
        const std::vector<Prompt> prompts = Prompts(state);
        const View view{
            .time = game_info::Time(),
            .money = game_info::Money(),
            .place = game_info::PlaceName(place.x, place.y, state.motion.Ground()),
            .player = MarkPlayer(camera, canvas),
            .cursor = canvas.AnchorPoint(render::Anchor::Center),
            .prompts = prompts,
        };
        map_screen::Draw(painter, view);

        const float covered = 1.0f - SecondsBetween(state.openedAt, now) / kFadeInSeconds;
        painter.FillRect({0.0f, 0.0f, canvas.Width(), canvas.Height()}, kShade.Faded(covered));

#if defined(DEBUG)
        map_tools::CountFrame(state.motion.Current(), state.renderer, state.frameSeconds, mapSeconds);
        map_tools::DrawPanel(painter, state.motion.Current(), state.renderer);
#else
        static_cast<void>(mapSeconds);
#endif
    }
}
