#include "games/sa/map/MapScreen.h"

// <d3d9.h> brings in <windows.h>, whose min and max macros would break std::min and std::max.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX

#include <plugin.h>
#include <CMenuManager.h>
#include <CPad.h>
#include <RenderWare.h>
#include <common.h>
#include <extensions/Screen.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <optional>
#include <system_error>

#include "core/Input.h"
#include "core/Log.h"
#include "core/Module.h"
#include "core/map/Camera.h"
#include "core/map/Renderer.h"
#include "core/map/Scene.h"
#include "core/render/Canvas.h"
#include "core/render/Color.h"
#include "core/render/Painter.h"
#include "games/sa/map/MapTools.h"

namespace parallax::sa::map_screen
{
    namespace
    {
        using Clock = std::chrono::steady_clock;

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
        const CVector player = FindPlayerCoors();
        state.motion.JumpTo(player.x, player.y, kOpeningDistance, state.scene->heights);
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

        // Where the player is.
        const CVector player = FindPlayerCoors();
        const auto [x, y, z, w] = map::Project(camera, player.x, player.y, player.z);
        if (w > 0.0f && std::abs(x) < w && std::abs(y) < w)
        {
            const float px = (x / w * 0.5f + 0.5f) * canvas.Width();
            const float py = (0.5f - y / w * 0.5f) * canvas.Height();
            painter.FillRoundedRect({px - 13.0f, py - 13.0f, px + 13.0f, py + 13.0f}, 13.0f, kShade);
            painter.FillRoundedRect({px - 9.0f, py - 9.0f, px + 9.0f, py + 9.0f}, 9.0f, render::colors::kWhite);
        }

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
