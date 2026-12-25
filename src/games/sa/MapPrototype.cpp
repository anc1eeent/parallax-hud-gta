#include "games/sa/MapPrototype.h"

// <d3d9.h> brings in <windows.h>, whose min and max macros would break std::min and std::max.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX

#include <plugin.h>
#include <CMenuManager.h>
#include <CPad.h>
#include <RenderWare.h>
#include <common.h>
#include <extensions/Screen.h>

#include <d3d9.h>
#include <wrl/client.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <format>
#include <fstream>
#include <optional>
#include <vector>

#include "core/Input.h"
#include "core/Log.h"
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
        using Microsoft::WRL::ComPtr;

        // --- The scene file ---------------------------------------------------------------------
        // Written by the research script. A header, a coarse grid of ground heights, then the tiles.

        constexpr int kGridSize = 64;
        constexpr float kGridCell = 100.0f;
        constexpr float kWorldEdge = 3200.0f;

        struct FileHeader
        {
            char magic[4];
            std::uint32_t version;
            std::uint32_t tileCount;
            std::uint32_t waterColor;
        };

        struct Vertex
        {
            float x, y, z;
            std::uint32_t color;
        };
        constexpr DWORD kVertexFormat = D3DFVF_XYZ | D3DFVF_DIFFUSE;

        // The triangles of a tile, in the order they are stored: ground and roads, buildings, small details.
        struct TileHeader
        {
            float low[3];
            float high[3];
            std::uint32_t vertexCount;
            std::uint32_t indexCounts[3];
        };

        struct Tile
        {
            TileHeader header{};
            ComPtr<IDirect3DVertexBuffer9> vertices;
            ComPtr<IDirect3DIndexBuffer9> indices;
        };

        struct Scene
        {
            std::uint32_t waterColor = 0;
            std::array<float, kGridSize * kGridSize> heights{};
            std::vector<Tile> tiles;
        };

        // --- The camera -------------------------------------------------------------------------

        constexpr float kFieldOfView = 35.0f * 3.14159265f / 180.0f;
        constexpr float kNearest = 320.0f;
        constexpr float kFarthest = 9600.0f;
        // The map is flat above the first distance and fully tilted below the second one.
        constexpr float kFlatFrom = 3200.0f;
        constexpr float kTiltedFrom = 550.0f;
        constexpr float kFullTilt = 56.0f * 3.14159265f / 180.0f;
        // Small details are left out farther than this from the camera.
        constexpr float kDetailDistance = 2000.0f;

        struct View
        {
            float x = 0.0f;
            float y = 0.0f;
            float distance = kFarthest;
            float turn = 0.0f;
            float tilt = 0.0f;
        };

        struct Vector
        {
            float x, y, z;
        };

        Vector Cross(const Vector& a, const Vector& b)
        {
            return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
        }

        float Dot(const Vector& a, const Vector& b)
        {
            return a.x * b.x + a.y * b.y + a.z * b.z;
        }

        std::optional<Scene> gScene;
        bool gFailed = false;
        bool gVisible = false;
        bool gFlat = false;
        View gTarget;
        View gCurrent;
        float gGround = 0.0f;
        Clock::time_point gLastFrame;
        float gFrameSeconds = 0.0f;
        std::uint32_t gTrianglesDrawn = 0;
        // The player's own Frame Limiter setting while the map keeps the limiter off.
        std::optional<bool> gSavedLimiter;
        // Frames and time since the last speed line in the log.
        int gLoggedFrames = 0;
        float gLoggedSeconds = 0.0f;

        IDirect3DDevice9* Device()
        {
            return static_cast<IDirect3DDevice9*>(RwD3D9GetCurrentD3DDevice());
        }

        bool LoadScene()
        {
            const Clock::time_point start = Clock::now();
            const std::filesystem::path path =
                std::filesystem::path(PARALLAX_DEV_ASSETS).parent_path() / "bin" / "research" / "map-scene.bin";
            std::ifstream file(path, std::ios::binary);
            FileHeader header{};
            if (!file.read(reinterpret_cast<char*>(&header), sizeof(header)) ||
                std::memcmp(header.magic, "PMAP", 4) != 0 || header.version != 1)
            {
                log::Error("Map prototype: can't read {}", path.string());
                return false;
            }

            Scene scene;
            scene.waterColor = header.waterColor;
            file.read(reinterpret_cast<char*>(scene.heights.data()), sizeof(scene.heights));

            IDirect3DDevice9* device = Device();
            std::size_t bytes = 0;
            scene.tiles.reserve(header.tileCount);
            for (std::uint32_t i = 0; device && i < header.tileCount; ++i)
            {
                Tile tile;
                if (!file.read(reinterpret_cast<char*>(&tile.header), sizeof(tile.header)))
                {
                    log::Error("Map prototype: the scene file ends early");
                    return false;
                }
                const UINT vertexBytes = tile.header.vertexCount * sizeof(Vertex);
                const UINT indexBytes = (tile.header.indexCounts[0] + tile.header.indexCounts[1] +
                                         tile.header.indexCounts[2]) *
                                        sizeof(std::uint16_t);
                // Managed buffers survive Alt+Tab and a change of resolution without extra work.
                void* memory = nullptr;
                if (FAILED(device->CreateVertexBuffer(vertexBytes, D3DUSAGE_WRITEONLY, kVertexFormat, D3DPOOL_MANAGED,
                                                      &tile.vertices, nullptr)) ||
                    FAILED(tile.vertices->Lock(0, 0, &memory, 0)))
                {
                    log::Error("Map prototype: no memory for the vertices of tile {}", i);
                    return false;
                }
                file.read(static_cast<char*>(memory), vertexBytes);
                tile.vertices->Unlock();
                if (FAILED(device->CreateIndexBuffer(indexBytes, D3DUSAGE_WRITEONLY, D3DFMT_INDEX16, D3DPOOL_MANAGED,
                                                     &tile.indices, nullptr)) ||
                    FAILED(tile.indices->Lock(0, 0, &memory, 0)))
                {
                    log::Error("Map prototype: no memory for the triangles of tile {}", i);
                    return false;
                }
                file.read(static_cast<char*>(memory), indexBytes);
                tile.indices->Unlock();
                bytes += vertexBytes + indexBytes;
                scene.tiles.push_back(std::move(tile));
            }
            if (!device || !file)
            {
                log::Error("Map prototype: the scene couldn't be loaded");
                return false;
            }

            gScene = std::move(scene);
            log::Info("Map prototype: {} tiles, {:.1f} MB, loaded in {} ms", gScene->tiles.size(),
                      static_cast<double>(bytes) / (1024.0 * 1024.0),
                      std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - start).count());
            return true;
        }

        // The height of the ground at a point, blended between the cells of the grid.
        float GroundAt(float x, float y)
        {
            const float gx = std::clamp((x + kWorldEdge) / kGridCell - 0.5f, 0.0f, kGridSize - 1.001f);
            const float gy = std::clamp((y + kWorldEdge) / kGridCell - 0.5f, 0.0f, kGridSize - 1.001f);
            const int ix = static_cast<int>(gx);
            const int iy = static_cast<int>(gy);
            const float fx = gx - ix;
            const float fy = gy - iy;
            const auto cell = [](int cx, int cy) { return gScene->heights[cy * kGridSize + cx]; };
            return std::lerp(std::lerp(cell(ix, iy), cell(ix + 1, iy), fx),
                             std::lerp(cell(ix, iy + 1), cell(ix + 1, iy + 1), fx), fy);
        }

        // The closer the camera, the more it tilts. Even steps of zoom are even steps of the logarithm.
        float TiltFor(float distance)
        {
            const float t = std::clamp(std::log(kFlatFrom / distance) / std::log(kFlatFrom / kTiltedFrom), 0.0f, 1.0f);
            return kFullTilt * t * t * (3.0f - 2.0f * t);
        }

        // --- Drawing ----------------------------------------------------------------------------

        struct Camera
        {
            Vector eye;
            D3DMATRIX view;
            D3DMATRIX projection;
            std::array<float, 16> combined; // view * projection, for vectors written as rows
        };

        Camera MakeCamera(const View& view, float ground, float aspect)
        {
            const float st = std::sin(view.tilt);
            const float ct = std::cos(view.tilt);
            const float sy = std::sin(view.turn);
            const float cy = std::cos(view.turn);
            const Vector forward{sy * st, cy * st, -ct};
            const Vector right{cy, -sy, 0.0f};
            const Vector up = Cross(right, forward);
            Camera camera{};
            camera.eye = {view.x - forward.x * view.distance, view.y - forward.y * view.distance,
                          ground - forward.z * view.distance};

            const float viewRows[16] = {
                right.x, up.x, forward.x, 0.0f,
                right.y, up.y, forward.y, 0.0f,
                right.z, up.z, forward.z, 0.0f,
                -Dot(right, camera.eye), -Dot(up, camera.eye), -Dot(forward, camera.eye), 1.0f,
            };
            const float nearPlane = view.distance * 0.08f;
            const float farPlane = view.distance * 4.0f + 6000.0f;
            const float scaleY = 1.0f / std::tan(kFieldOfView * 0.5f);
            const float depth = farPlane / (farPlane - nearPlane);
            const float projectionRows[16] = {
                scaleY / aspect, 0.0f, 0.0f, 0.0f,
                0.0f, scaleY, 0.0f, 0.0f,
                0.0f, 0.0f, depth, 1.0f,
                0.0f, 0.0f, -nearPlane * depth, 0.0f,
            };
            std::memcpy(&camera.view, viewRows, sizeof(viewRows));
            std::memcpy(&camera.projection, projectionRows, sizeof(projectionRows));
            for (int row = 0; row < 4; ++row)
            {
                for (int column = 0; column < 4; ++column)
                {
                    float sum = 0.0f;
                    for (int k = 0; k < 4; ++k)
                    {
                        sum += viewRows[row * 4 + k] * projectionRows[k * 4 + column];
                    }
                    camera.combined[row * 4 + column] = sum;
                }
            }
            return camera;
        }

        std::array<float, 4> Project(const Camera& camera, float x, float y, float z)
        {
            std::array<float, 4> result{};
            for (int column = 0; column < 4; ++column)
            {
                result[column] = x * camera.combined[column] + y * camera.combined[4 + column] +
                                 z * camera.combined[8 + column] + camera.combined[12 + column];
            }
            return result;
        }

        // A tile is out of view when all corners of its box are beyond the same edge of the screen.
        bool InView(const Camera& camera, const TileHeader& tile)
        {
            std::array<int, 6> outside{};
            for (int corner = 0; corner < 8; ++corner)
            {
                const auto [x, y, z, w] =
                    Project(camera, corner & 1 ? tile.high[0] : tile.low[0], corner & 2 ? tile.high[1] : tile.low[1],
                            corner & 4 ? tile.high[2] : tile.low[2]);
                outside[0] += x < -w;
                outside[1] += x > w;
                outside[2] += y < -w;
                outside[3] += y > w;
                outside[4] += z < 0.0f;
                outside[5] += z > w;
            }
            return std::none_of(outside.begin(), outside.end(), [](int count) { return count == 8; });
        }

        void DrawScene(IDirect3DDevice9* device, const Camera& camera)
        {
            // Remembers every state of the device and puts it back, so RenderWare's own record stays true.
            ComPtr<IDirect3DStateBlock9> saved;
            if (FAILED(device->CreateStateBlock(D3DSBT_ALL, &saved)))
            {
                return;
            }

            device->Clear(0, nullptr, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER, gScene->waterColor, 1.0f, 0);

            constexpr D3DMATRIX kIdentity{{{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}}};
            device->SetTransform(D3DTS_WORLD, &kIdentity);
            device->SetTransform(D3DTS_VIEW, &camera.view);
            device->SetTransform(D3DTS_PROJECTION, &camera.projection);
            device->SetVertexShader(nullptr);
            device->SetPixelShader(nullptr);
            device->SetFVF(kVertexFormat);
            device->SetTexture(0, nullptr);
            device->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
            device->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_DIFFUSE);
            device->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1);
            device->SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_DIFFUSE);
            device->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
            device->SetTextureStageState(1, D3DTSS_ALPHAOP, D3DTOP_DISABLE);

            constexpr std::pair<D3DRENDERSTATETYPE, DWORD> kStates[] = {
                {D3DRS_LIGHTING, FALSE},          {D3DRS_ZENABLE, D3DZB_TRUE},
                {D3DRS_ZWRITEENABLE, TRUE},       {D3DRS_ZFUNC, D3DCMP_LESSEQUAL},
                {D3DRS_CULLMODE, D3DCULL_NONE},   {D3DRS_SHADEMODE, D3DSHADE_FLAT},
                {D3DRS_ALPHABLENDENABLE, FALSE},  {D3DRS_ALPHATESTENABLE, FALSE},
                {D3DRS_FOGENABLE, FALSE},         {D3DRS_SPECULARENABLE, FALSE},
                {D3DRS_STENCILENABLE, FALSE},     {D3DRS_SCISSORTESTENABLE, FALSE},
                {D3DRS_CLIPPING, TRUE},           {D3DRS_CLIPPLANEENABLE, 0},
                {D3DRS_FILLMODE, D3DFILL_SOLID},  {D3DRS_COLORWRITEENABLE, 0x0F},
                {D3DRS_SRGBWRITEENABLE, FALSE},   {D3DRS_DEPTHBIAS, 0},
                {D3DRS_SLOPESCALEDEPTHBIAS, 0},   {D3DRS_VERTEXBLEND, D3DVBF_DISABLE},
                {D3DRS_INDEXEDVERTEXBLENDENABLE, FALSE},
            };
            for (const auto& [state, value] : kStates)
            {
                device->SetRenderState(state, value);
            }

            // The sea at height 0 covers the sea bed.
            constexpr float kSea = 20000.0f;
            const std::uint32_t water = gScene->waterColor;
            const Vertex sea[4] = {
                {-kSea, -kSea, 0.0f, water}, {kSea, -kSea, 0.0f, water},
                {-kSea, kSea, 0.0f, water},  {kSea, kSea, 0.0f, water},
            };
            device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, sea, sizeof(Vertex));

            gTrianglesDrawn = 0;
            for (const Tile& tile : gScene->tiles)
            {
                const TileHeader& header = tile.header;
                if (!InView(camera, header))
                {
                    continue;
                }
                const float dx = (header.low[0] + header.high[0]) * 0.5f - camera.eye.x;
                const float dy = (header.low[1] + header.high[1]) * 0.5f - camera.eye.y;
                const float dz = header.high[2] - camera.eye.z;
                const bool details = dx * dx + dy * dy + dz * dz < kDetailDistance * kDetailDistance;
                const UINT triangles =
                    (header.indexCounts[0] + header.indexCounts[1] + (details ? header.indexCounts[2] : 0)) / 3;
                if (triangles == 0)
                {
                    continue;
                }
                device->SetStreamSource(0, tile.vertices.Get(), 0, sizeof(Vertex));
                device->SetIndices(tile.indices.Get());
                device->DrawIndexedPrimitive(D3DPT_TRIANGLELIST, 0, 0, header.vertexCount, 0, triangles);
                gTrianglesDrawn += triangles;
            }

            saved->Apply();
        }

        void DrawOverlay(const Camera& camera)
        {
            const render::Canvas canvas(SCREEN_WIDTH, SCREEN_HEIGHT);
            render::Painter painter(canvas);
            constexpr render::Color kWhite = render::colors::kWhite;
            constexpr render::Color kDark = render::Color::FromHex(0x16241A);

            // Where the player is, only in the game: on the start screen the player is hidden far above.
            if (!panorama::IsActive())
            {
                const CVector player = FindPlayerCoors();
                const auto [x, y, z, w] = Project(camera, player.x, player.y, player.z);
                if (w > 0.0f && std::abs(x) < w && std::abs(y) < w)
                {
                    const float px = (x / w * 0.5f + 0.5f) * canvas.Width();
                    const float py = (0.5f - y / w * 0.5f) * canvas.Height();
                    painter.FillRoundedRect({px - 13.0f, py - 13.0f, px + 13.0f, py + 13.0f}, 13.0f, kDark);
                    painter.FillRoundedRect({px - 9.0f, py - 9.0f, px + 9.0f, py + 9.0f}, 9.0f, kWhite);
                }
            }

            const render::Rect bar = canvas.Place(render::Anchor::BottomLeft, {32.0f, -32.0f}, {1180.0f, 84.0f});
            painter.FillRoundedRect(bar, 8.0f, kDark.WithAlpha(215));
            const float fps = gFrameSeconds > 0.0f ? 1.0f / gFrameSeconds : 0.0f;
            painter.DrawString({bar.left + 20.0f, bar.top + 18.0f},
                               std::format("Map prototype   {:.0f} FPS   {} thousand triangles   distance {:.0f} m   tilt {:.0f}",
                                           fps, gTrianglesDrawn / 1000, gCurrent.distance,
                                           gCurrent.tilt * 180.0f / 3.14159265f),
                               {fonts::TextMedium(), 22.0f, kWhite, 0.0f});
            painter.DrawString({bar.left + 20.0f, bar.top + 52.0f},
                               "Wheel or + -  zoom     WASD or drag  move     Q E  turn     T  2D view     Home  reset     F11  close",
                               {fonts::Text(), 20.0f, kWhite.WithAlpha(210), 0.0f});
        }

        // Writes the average speed every two seconds, to compare zoom levels after a test.
        void LogSpeed(float seconds)
        {
            ++gLoggedFrames;
            gLoggedSeconds += seconds;
            if (gLoggedSeconds < 2.0f)
            {
                return;
            }
            log::Info("Map prototype speed: {:.0f} FPS, {} triangles at {:.0f} m, tilt {:.0f}",
                      static_cast<float>(gLoggedFrames) / gLoggedSeconds, gTrianglesDrawn, gCurrent.distance,
                      gCurrent.tilt * 180.0f / 3.14159265f);
            gLoggedFrames = 0;
            gLoggedSeconds = 0.0f;
        }

        void Draw()
        {
            if (!gVisible || !gScene || FrontEndMenuManager.m_bMenuActive)
            {
                return;
            }
            IDirect3DDevice9* device = Device();
            if (!device)
            {
                return;
            }

            const Clock::time_point now = Clock::now();
            const float seconds = std::clamp(std::chrono::duration<float>(now - gLastFrame).count(), 0.0001f, 0.1f);
            gLastFrame = now;
            gFrameSeconds = std::lerp(gFrameSeconds, seconds, 0.05f);

            // The camera follows the target smoothly, at the same pace at any frame rate.
            const float follow = 1.0f - std::exp(-seconds * 9.0f);
            gTarget.tilt = gFlat ? 0.0f : TiltFor(gTarget.distance);
            gCurrent.x = std::lerp(gCurrent.x, gTarget.x, follow);
            gCurrent.y = std::lerp(gCurrent.y, gTarget.y, follow);
            gCurrent.distance = std::exp(std::lerp(std::log(gCurrent.distance), std::log(gTarget.distance), follow));
            gCurrent.turn = std::lerp(gCurrent.turn, gTarget.turn, follow);
            gCurrent.tilt = std::lerp(gCurrent.tilt, gTarget.tilt, follow);
            gGround = std::lerp(gGround, GroundAt(gCurrent.x, gCurrent.y), follow);

            const Camera camera = MakeCamera(gCurrent, gGround, SCREEN_WIDTH / SCREEN_HEIGHT);
            DrawScene(device, camera);
            DrawOverlay(camera);
            LogSpeed(seconds);
        }

        // --- Keys -------------------------------------------------------------------------------

        void ResetView()
        {
            gTarget = {};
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
            gLoggedFrames = 0;
            gLoggedSeconds = 0.0f;
            ResetView();
            if (!panorama::IsActive())
            {
                // In the game the map opens above the player.
                const CVector player = FindPlayerCoors();
                gTarget.x = player.x;
                gTarget.y = player.y;
                gTarget.distance = 1500.0f;
            }
            gCurrent = gTarget;
            gCurrent.tilt = TiltFor(gCurrent.distance);
            gGround = GroundAt(gCurrent.x, gCurrent.y);
        }

        void Close()
        {
            gVisible = false;
            log::Info("Map prototype closed: {:.0f} FPS, {} triangles at {:.0f} m", 1.0f / gFrameSeconds,
                      gTrianglesDrawn, gCurrent.distance);
            if (!panorama::IsActive())
            {
                CPad::GetPad(0)->DisablePlayerControls = 0;
            }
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
            gTarget.distance = std::clamp(gTarget.distance * std::exp(zoom), kNearest, kFarthest);

            // Moving goes along the screen, however the map is turned.
            float right = 0.0f;
            float up = 0.0f;
            const float step = gTarget.distance * 0.7f * seconds;
            right += (input::IsDown('D') || input::IsDown(VK_RIGHT)) ? step : 0.0f;
            right -= (input::IsDown('A') || input::IsDown(VK_LEFT)) ? step : 0.0f;
            up += (input::IsDown('W') || input::IsDown(VK_UP)) ? step : 0.0f;
            up -= (input::IsDown('S') || input::IsDown(VK_DOWN)) ? step : 0.0f;
            if (mouse.lmb)
            {
                const float unitsPerPixel = 2.0f * gCurrent.distance * std::tan(kFieldOfView * 0.5f) / SCREEN_HEIGHT;
                right -= mouse.x * unitsPerPixel;
                up -= mouse.y * unitsPerPixel;
            }
            const float sy = std::sin(gCurrent.turn);
            const float cy = std::cos(gCurrent.turn);
            gTarget.x = std::clamp(gTarget.x + right * cy + up * sy, -3000.0f, 3000.0f);
            gTarget.y = std::clamp(gTarget.y - right * sy + up * cy, -3000.0f, 3000.0f);

            gTarget.turn += input::IsDown('E') ? 1.4f * seconds : 0.0f;
            gTarget.turn -= input::IsDown('Q') ? 1.4f * seconds : 0.0f;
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
            if (!panorama::IsActive())
            {
                // The game goes on behind the map; the player must not walk with the same keys.
                CPad::GetPad(0)->DisablePlayerControls = 1;
            }
            if (input::Pressed('T'))
            {
                gFlat = !gFlat;
            }
            if (input::Pressed(VK_HOME))
            {
                ResetView();
            }
            Move();
            // The screens under the map must not act on the same keys.
            input::Consume();
        }
    }

    void Install()
    {
        plugin::Events::drawingEvent += [] { Draw(); };
        // Before the mod's own screens handle their keys, right after the keyboard is read.
        plugin::Events::gameProcessEvent.before += [] {
            HandleInput();
            LiftFrameLimiter(gVisible && !FrontEndMenuManager.m_bMenuActive && !settings_screen::IsOpen());
        };
        plugin::Events::shutdownRwEvent += [] { gScene.reset(); };
    }
}
