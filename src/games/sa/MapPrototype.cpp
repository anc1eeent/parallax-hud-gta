#include "games/sa/MapPrototype.h"

// <d3d9.h> brings in <windows.h>, whose min and max macros would break std::min and std::max.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX

#include <plugin.h>
#include <safetyhook.hpp>
#include <CMenuManager.h>
#include <CPad.h>
#include <CTimer.h>
#include <RenderWare.h>
#include <common.h>
#include <extensions/Screen.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <format>
#include <optional>

#include "core/Input.h"
#include "core/Log.h"
#include "core/map/Camera.h"
#include "core/map/Renderer.h"
#include "core/map/Scene.h"
#include "core/render/Canvas.h"
#include "core/render/Color.h"
#include "core/render/Painter.h"
#include "games/sa/Fonts.h"
#include "games/sa/Panorama.h"
#include "games/sa/SettingsScreen.h"

namespace parallax::sa::map_prototype
{
    namespace
    {
        using Clock = std::chrono::steady_clock;

        std::optional<map::Scene> gScene;
        map::Renderer gRenderer;
        map::CameraMotion gMotion;
        bool gFailed = false;
        bool gVisible = false;
        Clock::time_point gLastFrame;
        float gFrameSeconds = 0.0f;
        // The player's own Frame Limiter setting while the map keeps the limiter off.
        std::optional<bool> gSavedLimiter;
        int gMarks = 0;
        bool gGameHeld = false;

        IDirect3DDevice9* Device()
        {
            return static_cast<IDirect3DDevice9*>(RwD3D9GetCurrentD3DDevice());
        }

        // --- Where the time of a frame goes -----------------------------------------------------

        enum class Stage
        {
            Game, // the part of the game that goes on behind the map
            Map,
            Show, // hands the picture over to Windows, and waits for the screen or the video card
            Count,
        };
        using Stages = std::array<float, static_cast<std::size_t>(Stage::Count)>;

        // Sums since the last speed line in the log, in seconds.
        struct SpeedLog
        {
            int frames = 0;
            float seconds = 0.0f;
            Stages stages{};
        };
        SpeedLog gSpeed;
        // The averages of the last line, in milliseconds.
        Stages gStageTimes{};

        // Adds the time until the end of its block to a stage.
        class StageTimer
        {
        public:
            explicit StageTimer(Stage stage) : stage_(stage), start_(Clock::now()) {}
            ~StageTimer()
            {
                gSpeed.stages[static_cast<std::size_t>(stage_)] +=
                    std::chrono::duration<float>(Clock::now() - start_).count();
            }
            StageTimer(const StageTimer&) = delete;
            StageTimer& operator=(const StageTimer&) = delete;

        private:
            Stage stage_;
            Clock::time_point start_;
        };

        float TimeOf(Stage stage)
        {
            return gStageTimes[static_cast<std::size_t>(stage)];
        }

        // For comparing test results: the speed means nothing without the video card and the resolution.
        void LogVideoCard(IDirect3DDevice9* device)
        {
            map::ComPtr<IDirect3D9> direct3d;
            D3DDEVICE_CREATION_PARAMETERS created{};
            D3DADAPTER_IDENTIFIER9 card{};
            if (SUCCEEDED(device->GetDirect3D(&direct3d)) && SUCCEEDED(device->GetCreationParameters(&created)) &&
                SUCCEEDED(direct3d->GetAdapterIdentifier(created.AdapterOrdinal, 0, &card)))
            {
                log::Info("Map prototype: {} at {}x{}", card.Description, static_cast<int>(SCREEN_WIDTH),
                          static_cast<int>(SCREEN_HEIGHT));
            }
        }

        // --- Drawing ----------------------------------------------------------------------------

        void DrawOverlay(const map::Camera& camera)
        {
            const render::Canvas canvas(SCREEN_WIDTH, SCREEN_HEIGHT);
            render::Painter painter(canvas);
            constexpr render::Color kWhite = render::colors::kWhite;
            constexpr render::Color kDark = render::Color::FromHex(0x16241A);

            // Where the player is, only in the game: on the start screen the player is hidden far above.
            if (!panorama::IsActive())
            {
                const CVector player = FindPlayerCoors();
                const auto [x, y, z, w] = map::Project(camera, player.x, player.y, player.z);
                if (w > 0.0f && std::abs(x) < w && std::abs(y) < w)
                {
                    const float px = (x / w * 0.5f + 0.5f) * canvas.Width();
                    const float py = (0.5f - y / w * 0.5f) * canvas.Height();
                    painter.FillRoundedRect({px - 13.0f, py - 13.0f, px + 13.0f, py + 13.0f}, 13.0f, kDark);
                    painter.FillRoundedRect({px - 9.0f, py - 9.0f, px + 9.0f, py + 9.0f}, 9.0f, kWhite);
                }
            }

            const render::Rect bar = canvas.Place(render::Anchor::BottomLeft, {32.0f, -32.0f}, {1320.0f, 118.0f});
            painter.FillRoundedRect(bar, 8.0f, kDark.WithAlpha(215));
            const float fps = gFrameSeconds > 0.0f ? 1.0f / gFrameSeconds : 0.0f;
            const map::View& view = gMotion.Current();
            painter.DrawString({bar.left + 20.0f, bar.top + 18.0f},
                               std::format("Map prototype   {:.0f} FPS   {} thousand triangles   place {:.0f}, {:.0f}   "
                                           "distance {:.0f} m   marks {}",
                                           fps, gRenderer.LastStats().triangles / 1000, view.x, view.y, view.distance, gMarks),
                               {fonts::TextMedium(), 22.0f, kWhite, 0.0f});
            painter.DrawString({bar.left + 20.0f, bar.top + 52.0f},
                               std::format("Milliseconds   game {:.1f}   map {:.1f}   showing {:.1f}   video card {:.1f}",
                                           TimeOf(Stage::Game), TimeOf(Stage::Map), TimeOf(Stage::Show),
                                           gRenderer.GpuMilliseconds()),
                               {fonts::Text(), 20.0f, kWhite, 0.0f});
            painter.DrawString({bar.left + 20.0f, bar.top + 84.0f},
                               "Wheel or + -  zoom     WASD or drag  move     Q E  turn     T  2D view     Home  reset     "
                               "M  mark a flaw     F11  close",
                               {fonts::Text(), 20.0f, kWhite.WithAlpha(210), 0.0f});
        }

        // Writes the average speed every two seconds, to compare zoom levels after a test. The stages tell what to
        // speed up; what is missing from the whole frame is the rest of the game.
        void LogSpeed(float seconds)
        {
            ++gSpeed.frames;
            gSpeed.seconds += seconds;
            if (gSpeed.seconds < 2.0f)
            {
                return;
            }
            const map::View& view = gMotion.Current();
            const map::Renderer::Stats& stats = gRenderer.LastStats();
            const float frames = static_cast<float>(gSpeed.frames);
            std::ranges::transform(gSpeed.stages, gStageTimes.begin(),
                                   [frames](float sum) { return sum / frames * 1000.0f; });
            log::Info("Map prototype speed: {:.0f} FPS, a frame {:.1f} ms: game {:.2f}, map {:.2f}, showing {:.2f}; "
                      "video card {:.2f} ms, {} triangles in {} draws at {:.0f} m, tilt {:.0f}",
                      frames / gSpeed.seconds, gSpeed.seconds / frames * 1000.0f, TimeOf(Stage::Game),
                      TimeOf(Stage::Map), TimeOf(Stage::Show), gRenderer.GpuMilliseconds(), stats.triangles, stats.drawCalls,
                      view.distance, view.tilt * 180.0f / 3.14159265f);
            gSpeed = {};
        }

        bool CoversScreen()
        {
            return gVisible && gScene && !FrontEndMenuManager.m_bMenuActive;
        }

        void Draw()
        {
            IDirect3DDevice9* device = CoversScreen() ? Device() : nullptr;
            if (!device)
            {
                return;
            }

            const Clock::time_point now = Clock::now();
            const float seconds = std::clamp(std::chrono::duration<float>(now - gLastFrame).count(), 0.0001f, 0.1f);
            gLastFrame = now;
            gFrameSeconds = std::lerp(gFrameSeconds, seconds, 0.05f);
            gMotion.Update(seconds, gScene->heights);

            const map::Camera camera =
                map::MakeCamera(gMotion.Current(), gMotion.Ground(), SCREEN_WIDTH / SCREEN_HEIGHT, gScene->heights);
            {
                const StageTimer timer(Stage::Map);
                gRenderer.Draw(device, *gScene, camera);
            }
            DrawOverlay(camera);
            LogSpeed(seconds);
        }

        // --- The world behind the map -----------------------------------------------------------

        // The functions of the game that a frame consists of.
        constexpr std::uintptr_t kProcessGame = 0x53BEE0;         // CGame::Process()
        constexpr std::uintptr_t kConstructRenderList = 0x5556E0; // CRenderer::ConstructRenderList()
        constexpr std::uintptr_t kPreRender = 0x553910;           // CRenderer::PreRender()
        constexpr std::uintptr_t kRenderScene = 0x53DF40;         // RenderScene(): the world
        constexpr std::uintptr_t kRenderEffects = 0x53E170;       // RenderEffects(): shadows, particles, coronas
        constexpr std::uintptr_t kShowPicture = 0x745240;         // psCameraShowRaster(camera)

        // Function-local statics, constructed on first use (see Log.cpp for why).
        template <std::uintptr_t Address>
        SafetyHookInline& HookAt()
        {
            static SafetyHookInline hook;
            return hook;
        }

        template <std::uintptr_t Address, typename Function>
        bool Replace(Function* replacement)
        {
            HookAt<Address>() =
                safetyhook::create_inline(reinterpret_cast<void*>(Address), reinterpret_cast<void*>(replacement));
            return static_cast<bool>(HookAt<Address>());
        }

        void ProcessGame()
        {
            const StageTimer timer(Stage::Game);
            HookAt<kProcessGame>().call<void>();
        }

        RwCamera* ShowPicture(RwCamera* camera)
        {
            const StageTimer timer(Stage::Show);
            return HookAt<kShowPicture>().call<RwCamera*>(camera);
        }

        // The map covers the whole screen, so nobody sees the world that the game draws behind it. Leaving that
        // out, and the search for what to draw, gives the map the time of a whole frame of the game.
        template <std::uintptr_t Address>
        void UnlessCovered()
        {
            if (!CoversScreen())
            {
                HookAt<Address>().template call<void>();
            }
        }

        // The game stands still behind the map, as it does behind its own pause menu: moving a world that nobody
        // sees takes longer than drawing the map. While the menu is open, the pause belongs to the menu.
        void HoldGame(bool hold)
        {
            if (hold)
            {
                CTimer::StartUserPause();
            }
            else if (gGameHeld && !FrontEndMenuManager.m_bMenuActive)
            {
                CTimer::EndUserPause();
            }
            gGameHeld = hold;
        }

        void HookFrame()
        {
            if (!Replace<kConstructRenderList>(&UnlessCovered<kConstructRenderList>) ||
                !Replace<kPreRender>(&UnlessCovered<kPreRender>) ||
                !Replace<kRenderScene>(&UnlessCovered<kRenderScene>) ||
                !Replace<kRenderEffects>(&UnlessCovered<kRenderEffects>))
            {
                log::Warning("Map prototype: the world is drawn behind the map, so the map is slower than it could be");
            }
            if (!Replace<kProcessGame>(&ProcessGame) || !Replace<kShowPicture>(&ShowPicture))
            {
                log::Warning("Map prototype: some parts of a frame can't be measured");
            }
        }

        // --- Keys -------------------------------------------------------------------------------

        bool LoadScene()
        {
            IDirect3DDevice9* device = Device();
            if (!device)
            {
                return false;
            }
            gScene = map::LoadScene(device, std::filesystem::path(PARALLAX_DEV_ASSETS).parent_path() / "bin" /
                                                "research" / "map-scene.bin");
            if (!gScene)
            {
                return false;
            }
            LogVideoCard(device);
            return true;
        }

        // The whole state from above.
        void ResetView()
        {
            gMotion.FlyTo(0.0f, 0.0f, map::kFarthest);
        }

        void Open()
        {
            if (!gScene && !gFailed)
            {
                gFailed = !LoadScene();
            }
            if (!gScene)
            {
                return;
            }
            gVisible = true;
            gFrameSeconds = 1.0f / 60.0f;
            gLastFrame = Clock::now();
            gSpeed = {};
            if (panorama::IsActive())
            {
                gMotion.JumpTo(0.0f, 0.0f, map::kFarthest, gScene->heights);
            }
            else
            {
                // In the game the map opens above the player.
                const CVector player = FindPlayerCoors();
                gMotion.JumpTo(player.x, player.y, 1500.0f, gScene->heights);
            }
        }

        void Close()
        {
            gVisible = false;
            gRenderer.ReleaseVideoMemory();
            log::Info("Map prototype closed: {:.0f} FPS at {:.0f} m", 1.0f / gFrameSeconds, gMotion.Current().distance);
        }

        void Move()
        {
            const float seconds = std::min(gFrameSeconds, 0.1f);
            const CMouseControllerState& mouse = CPad::NewMouseControllerState;

            // Zooming multiplies the distance, so every step feels the same from any height.
            float zoom = 0.0f;
            zoom -= (input::IsDown(VK_ADD) || input::IsDown(VK_OEM_PLUS) || input::IsDown(VK_PRIOR)) ? 1.6f * seconds : 0.0f;
            zoom += (input::IsDown(VK_SUBTRACT) || input::IsDown(VK_OEM_MINUS) || input::IsDown(VK_NEXT)) ? 1.6f * seconds : 0.0f;
            zoom -= mouse.wheelUp ? 0.22f : 0.0f;
            zoom += mouse.wheelDown ? 0.22f : 0.0f;
            gMotion.Zoom(zoom);

            // Moving goes along the screen, however the map is turned.
            float right = 0.0f;
            float up = 0.0f;
            const float step = gMotion.Target().distance * 0.7f * seconds;
            right += (input::IsDown('D') || input::IsDown(VK_RIGHT)) ? step : 0.0f;
            right -= (input::IsDown('A') || input::IsDown(VK_LEFT)) ? step : 0.0f;
            up += (input::IsDown('W') || input::IsDown(VK_UP)) ? step : 0.0f;
            up -= (input::IsDown('S') || input::IsDown(VK_DOWN)) ? step : 0.0f;
            if (mouse.lmb)
            {
                const float unitsPerPixel =
                    2.0f * gMotion.Current().distance * std::tan(map::kFieldOfView * 0.5f) / SCREEN_HEIGHT;
                right -= mouse.x * unitsPerPixel;
                up -= mouse.y * unitsPerPixel;
            }
            gMotion.Pan(right, up);

            const float turn = (input::IsDown('E') ? 1.0f : 0.0f) - (input::IsDown('Q') ? 1.0f : 0.0f);
            gMotion.Turn(turn * 1.4f * seconds);
        }

        // Writes the exact view to the log, so a flaw found in a test can be drawn again from the same side.
        void MarkFlaw()
        {
            ++gMarks;
            const map::View& view = gMotion.Current();
            log::Info("Map prototype mark {}: place {:.1f} {:.1f}, distance {:.1f}, turn {:.4f}, tilt {:.1f}", gMarks,
                      view.x, view.y, view.distance, view.turn, view.tilt * 180.0f / 3.14159265f);
        }

        // The limiter hides the real speed of the map, so it is off while the map is on the screen. The
        // player's setting comes back before any menu can save it.
        void LiftFrameLimiter(bool lift)
        {
            if (lift && !gSavedLimiter)
            {
                gSavedLimiter = FrontEndMenuManager.m_bPrefsVsync;
                FrontEndMenuManager.m_bPrefsVsync = false;
            }
            else if (!lift && gSavedLimiter)
            {
                FrontEndMenuManager.m_bPrefsVsync = *gSavedLimiter;
                gSavedLimiter.reset();
            }
        }

        void HandleInput()
        {
            if (FrontEndMenuManager.m_bMenuActive || settings_screen::IsOpen())
            {
                return;
            }
            if (input::Pressed(VK_F11))
            {
                gVisible ? Close() : Open();
                input::Consume();
                return;
            }
            if (!gVisible)
            {
                return;
            }
            if (input::Pressed('T'))
            {
                gMotion.SetFlat(!gMotion.IsFlat());
            }
            if (input::Pressed(VK_HOME))
            {
                ResetView();
            }
            if (input::Pressed('M'))
            {
                MarkFlaw();
            }
            Move();
            // The screens under the map must not act on the same keys.
            input::Consume();
        }
    }

    void Install()
    {
        HookFrame();
        plugin::Events::drawingEvent += [] { Draw(); };
        // Before the mod's own screens handle their keys, right after the keyboard is read.
        plugin::Events::gameProcessEvent.before += [] {
            HandleInput();
            HoldGame(CoversScreen());
            LiftFrameLimiter(gVisible && !FrontEndMenuManager.m_bMenuActive && !settings_screen::IsOpen());
        };
        plugin::Events::d3dLostEvent += [] { gRenderer.ReleaseVideoMemory(); };
        plugin::Events::shutdownRwEvent += []
        {
            gRenderer.ReleaseVideoMemory();
            gScene.reset();
        };
    }
}
