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
#include <span>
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
        // Written by the research script. A header, a coarse grid of ground heights, two pictures (the land
        // and the sea from above), then the chunks: square pieces of one layer each, sorted by layer.

        constexpr int kGridSize = 64;
        constexpr float kGridCell = 100.0f;
        constexpr float kWorldEdge = 3200.0f;
        // Both pictures cover a square with this side, centered on the middle of the map.
        constexpr float kPictureSide = 6144.0f;

        struct FileHeader
        {
            char magic[4];
            std::uint32_t version;
            std::uint32_t chunkCount;
            std::uint32_t waterColor;
        };

        struct PictureHeader
        {
            std::uint32_t size;
            std::uint32_t levels;
        };

        struct Vertex
        {
            float x, y, z;
            std::uint32_t color;
        };
        constexpr DWORD kVertexFormat = D3DFVF_XYZ | D3DFVF_DIFFUSE;

        enum class Layer : std::uint32_t
        {
            Ground,
            Water, // lakes and pools above the sea
            Buildings,
            Details, // small parts of buildings
            RoadEdges, // also dirt tracks and railways
            Roads,
            HighwayEdges,
            Highways,
            FarRoads, // wider roads for the view of the whole state
            FarHighways,
            Sea,
            Count,
        };
        constexpr std::size_t kLayerCount = static_cast<std::size_t>(Layer::Count);

        struct ChunkHeader
        {
            Layer layer;
            float low[3];
            float high[3];
            std::uint32_t vertexCount;
            std::uint32_t indexCount;
        };

        struct Chunk
        {
            ChunkHeader header{};
            ComPtr<IDirect3DVertexBuffer9> vertices;
            ComPtr<IDirect3DIndexBuffer9> indices;
        };

        struct Scene
        {
            std::uint32_t waterColor = 0;
            std::array<float, kGridSize * kGridSize> heights{};
            ComPtr<IDirect3DTexture9> land;
            ComPtr<IDirect3DTexture9> sea;
            std::array<std::vector<Chunk>, kLayerCount> layers;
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
        // The camera stays at least this high above the ground under it.
        constexpr float kClearance = 90.0f;
        // Farther than this the map shows wide roads without edges: thin ones would break up into dots.
        constexpr float kWideRoadsFrom = 3600.0f;
        // See SetShift.
        constexpr float kFullShiftUntil = 1000.0f;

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

        // Reads a picture compressed as DXT1, with all of its smaller levels.
        ComPtr<IDirect3DTexture9> LoadPicture(IDirect3DDevice9* device, std::ifstream& file)
        {
            PictureHeader header{};
            D3DCAPS9 caps{};
            if (!file.read(reinterpret_cast<char*>(&header), sizeof(header)) || FAILED(device->GetDeviceCaps(&caps)))
            {
                return nullptr;
            }
            // Old video cards can't hold the largest level; the next one is then the sharpest.
            std::uint32_t skipped = 0;
            while (skipped + 1 < header.levels && (header.size >> skipped) > caps.MaxTextureWidth)
            {
                ++skipped;
            }

            ComPtr<IDirect3DTexture9> texture;
            const UINT size = header.size >> skipped;
            if (FAILED(device->CreateTexture(size, size, header.levels - skipped, 0, D3DFMT_DXT1, D3DPOOL_MANAGED,
                                             &texture, nullptr)))
            {
                log::Error("Map prototype: no memory for a picture of {}x{}", size, size);
                return nullptr;
            }
            for (std::uint32_t level = 0; level < header.levels; ++level)
            {
                // Blocks of 4x4 pixels, 8 bytes each.
                const std::uint32_t blocks = std::max(1u, (header.size >> level) / 4);
                const std::streamsize rowBytes = static_cast<std::streamsize>(blocks) * 8;
                if (level < skipped)
                {
                    file.seekg(rowBytes * blocks, std::ios::cur);
                    continue;
                }
                D3DLOCKED_RECT locked{};
                if (FAILED(texture->LockRect(level - skipped, &locked, nullptr, 0)))
                {
                    return nullptr;
                }
                for (std::uint32_t row = 0; row < blocks; ++row)
                {
                    file.read(static_cast<char*>(locked.pBits) + static_cast<std::ptrdiff_t>(row) * locked.Pitch, rowBytes);
                }
                texture->UnlockRect(level - skipped);
            }
            return texture;
        }

        bool LoadChunk(IDirect3DDevice9* device, std::ifstream& file, Scene& scene)
        {
            Chunk chunk;
            ChunkHeader& header = chunk.header;
            if (!file.read(reinterpret_cast<char*>(&header), sizeof(header)) || header.layer >= Layer::Count)
            {
                log::Error("Map prototype: the scene file is damaged");
                return false;
            }
            const UINT vertexBytes = header.vertexCount * sizeof(Vertex);
            const UINT indexBytes = header.indexCount * sizeof(std::uint16_t);
            // Managed buffers survive Alt+Tab and a change of resolution without extra work.
            void* memory = nullptr;
            if (FAILED(device->CreateVertexBuffer(vertexBytes, D3DUSAGE_WRITEONLY, kVertexFormat, D3DPOOL_MANAGED,
                                                  &chunk.vertices, nullptr)) ||
                FAILED(chunk.vertices->Lock(0, 0, &memory, 0)))
            {
                log::Error("Map prototype: no memory for vertices");
                return false;
            }
            file.read(static_cast<char*>(memory), vertexBytes);
            chunk.vertices->Unlock();
            if (FAILED(device->CreateIndexBuffer(indexBytes, D3DUSAGE_WRITEONLY, D3DFMT_INDEX16, D3DPOOL_MANAGED,
                                                 &chunk.indices, nullptr)) ||
                FAILED(chunk.indices->Lock(0, 0, &memory, 0)))
            {
                log::Error("Map prototype: no memory for triangles");
                return false;
            }
            file.read(static_cast<char*>(memory), indexBytes);
            chunk.indices->Unlock();
            scene.layers[static_cast<std::size_t>(header.layer)].push_back(std::move(chunk));
            return true;
        }

        bool LoadScene()
        {
            const Clock::time_point start = Clock::now();
            const std::filesystem::path path =
                std::filesystem::path(PARALLAX_DEV_ASSETS).parent_path() / "bin" / "research" / "map-scene.bin";
            std::ifstream file(path, std::ios::binary);
            FileHeader header{};
            if (!file.read(reinterpret_cast<char*>(&header), sizeof(header)) ||
                std::memcmp(header.magic, "PMAP", 4) != 0)
            {
                log::Error("Map prototype: can't read {}", path.string());
                return false;
            }
            constexpr std::uint32_t kVersion = 2;
            if (header.version != kVersion)
            {
                log::Error("Map prototype: the scene file has version {}, version {} is needed", header.version, kVersion);
                return false;
            }
            IDirect3DDevice9* device = Device();
            if (!device)
            {
                return false;
            }

            Scene scene;
            scene.waterColor = header.waterColor;
            file.read(reinterpret_cast<char*>(scene.heights.data()), sizeof(scene.heights));
            scene.land = LoadPicture(device, file);
            scene.sea = LoadPicture(device, file);
            if (!scene.land || !scene.sea)
            {
                log::Error("Map prototype: the pictures of the ground couldn't be loaded");
                return false;
            }
            for (std::uint32_t i = 0; i < header.chunkCount; ++i)
            {
                if (!LoadChunk(device, file, scene))
                {
                    return false;
                }
            }
            if (!file)
            {
                log::Error("Map prototype: the scene file ends early");
                return false;
            }

            const double megabytes = static_cast<double>(file.tellg()) / (1024.0 * 1024.0);
            gScene = std::move(scene);
            log::Info("Map prototype: {} chunks, {:.1f} MB, loaded in {} ms", header.chunkCount, megabytes,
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
            Vector right;
            Vector up;
            Vector forward;
            float distance = 0.0f;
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
            camera.right = right;
            camera.up = up;
            camera.forward = forward;
            camera.distance = view.distance;
            camera.eye = {view.x - forward.x * view.distance, view.y - forward.y * view.distance,
                          ground - forward.z * view.distance};

            // In the tilted view a hill behind the target could swallow the camera.
            camera.eye.z = std::max(camera.eye.z, GroundAt(camera.eye.x, camera.eye.y) + kClearance);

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

        // A chunk is out of view when all corners of its box are beyond the same edge of the screen.
        bool InView(const Camera& camera, const ChunkHeader& chunk)
        {
            std::array<int, 6> outside{};
            for (int corner = 0; corner < 8; ++corner)
            {
                const auto [x, y, z, w] =
                    Project(camera, corner & 1 ? chunk.high[0] : chunk.low[0], corner & 2 ? chunk.high[1] : chunk.low[1],
                            corner & 4 ? chunk.high[2] : chunk.low[2]);
                outside[0] += x < -w;
                outside[1] += x > w;
                outside[2] += y < -w;
                outside[3] += y > w;
                outside[4] += z < 0.0f;
                outside[5] += z > w;
            }
            return std::none_of(outside.begin(), outside.end(), [](int count) { return count == 8; });
        }

        // How a layer is drawn. Without a picture its vertices carry the whole color, one per triangle.
        struct Pass
        {
            Layer layer;
            IDirect3DTexture9* picture = nullptr;
            float shift = 0.0f; // how much nearer the layer counts as, as a part of its distance
        };

        // Roads lie almost exactly on the ground, so the depth buffer can't tell which one is on top. A layer
        // with a shift is drawn in its place but compared as if it were nearer.
        void SetShift(IDirect3DDevice9* device, const Camera& camera, float shift)
        {
            // From high above the same part of the distance would be tens of meters and show roads through bridges.
            const float limited = shift * std::min(1.0f, kFullShiftUntil / camera.distance);
            D3DMATRIX projection = camera.projection;
            projection.m[3][2] *= 1.0f + limited;
            device->SetTransform(D3DTS_PROJECTION, &projection);
        }

        // Lays a picture over the map from above: places it by the world position instead of coordinates in the
        // vertices. Direct3D gives the position as the camera sees it, so the matrix undoes the view first.
        void SetPicture(IDirect3DDevice9* device, const Camera& camera, IDirect3DTexture9* picture)
        {
            device->SetTexture(0, picture);
            if (!picture)
            {
                device->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
                device->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_DIFFUSE);
                device->SetTextureStageState(0, D3DTSS_TEXCOORDINDEX, D3DTSS_TCI_PASSTHRU);
                device->SetTextureStageState(0, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE);
                device->SetRenderState(D3DRS_SHADEMODE, D3DSHADE_FLAT);
                return;
            }
            constexpr float kScale = 1.0f / kPictureSide;
            const Vector& r = camera.right;
            const Vector& u = camera.up;
            const Vector& f = camera.forward;
            const D3DMATRIX place{{{
                r.x * kScale, r.y * kScale, 0.0f, 0.0f,
                u.x * kScale, u.y * kScale, 0.0f, 0.0f,
                f.x * kScale, f.y * kScale, 0.0f, 0.0f,
                camera.eye.x * kScale + 0.5f, camera.eye.y * kScale + 0.5f, 0.0f, 1.0f,
            }}};
            device->SetTransform(D3DTS_TEXTURE0, &place);
            device->SetTextureStageState(0, D3DTSS_TEXCOORDINDEX, D3DTSS_TCI_CAMERASPACEPOSITION);
            device->SetTextureStageState(0, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_COUNT2);
            // The vertices carry the light of the relief: a half is the picture as it is, more is brighter.
            device->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_MODULATE2X);
            device->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
            device->SetTextureStageState(0, D3DTSS_COLORARG2, D3DTA_DIFFUSE);
            device->SetRenderState(D3DRS_SHADEMODE, D3DSHADE_GOURAUD);
        }

        void DrawLayer(IDirect3DDevice9* device, const Camera& camera, const Pass& pass)
        {
            SetPicture(device, camera, pass.picture);
            SetShift(device, camera, pass.shift);
            for (const Chunk& chunk : gScene->layers[static_cast<std::size_t>(pass.layer)])
            {
                const ChunkHeader& header = chunk.header;
                if (!InView(camera, header))
                {
                    continue;
                }
                if (pass.layer == Layer::Details)
                {
                    const float dx = (header.low[0] + header.high[0]) * 0.5f - camera.eye.x;
                    const float dy = (header.low[1] + header.high[1]) * 0.5f - camera.eye.y;
                    const float dz = header.high[2] - camera.eye.z;
                    if (dx * dx + dy * dy + dz * dz > kDetailDistance * kDetailDistance)
                    {
                        continue;
                    }
                }
                const UINT triangles = header.indexCount / 3;
                device->SetStreamSource(0, chunk.vertices.Get(), 0, sizeof(Vertex));
                device->SetIndices(chunk.indices.Get());
                device->DrawIndexedPrimitive(D3DPT_TRIANGLELIST, 0, 0, header.vertexCount, 0, triangles);
                gTrianglesDrawn += triangles;
            }
        }

        // --- Smooth edges -----------------------------------------------------------------------

        // Straight lines of roads and roofs need several samples per pixel, whatever the player chose for the
        // game. The map is drawn into its own surface and copied to the screen, which merges the samples.
        struct SmoothTarget
        {
            ComPtr<IDirect3DSurface9> color;
            ComPtr<IDirect3DSurface9> depth;
            UINT width = 0;
            UINT height = 0;
        };
        std::optional<SmoothTarget> gSmooth;
        bool gSmoothFailed = false;

        // The surfaces live in video memory: Direct3D can't restart while they exist.
        void ReleaseSmoothTarget()
        {
            gSmooth.reset();
        }

        bool PrepareSmoothTarget(IDirect3DDevice9* device, const D3DSURFACE_DESC& screen)
        {
            if (gSmooth && gSmooth->width == screen.Width && gSmooth->height == screen.Height)
            {
                return true;
            }
            // With the game's own anti-aliasing on, the screen is smooth already.
            if (gSmoothFailed || screen.MultiSampleType != D3DMULTISAMPLE_NONE)
            {
                return false;
            }
            for (const D3DMULTISAMPLE_TYPE samples : {D3DMULTISAMPLE_8_SAMPLES, D3DMULTISAMPLE_4_SAMPLES,
                                                      D3DMULTISAMPLE_2_SAMPLES})
            {
                SmoothTarget target;
                target.width = screen.Width;
                target.height = screen.Height;
                if (SUCCEEDED(device->CreateRenderTarget(screen.Width, screen.Height, screen.Format, samples, 0, FALSE,
                                                         &target.color, nullptr)) &&
                    SUCCEEDED(device->CreateDepthStencilSurface(screen.Width, screen.Height, D3DFMT_D24S8, samples, 0,
                                                                TRUE, &target.depth, nullptr)))
                {
                    log::Info("Map prototype: smooth edges with {} samples", static_cast<int>(samples));
                    gSmooth = std::move(target);
                    return true;
                }
            }
            log::Warning("Map prototype: no smooth edges on this video card");
            gSmoothFailed = true;
            return false;
        }

        void DrawScene(IDirect3DDevice9* device, const Camera& camera);

        void DrawSmoothScene(IDirect3DDevice9* device, const Camera& camera)
        {
            ComPtr<IDirect3DSurface9> screen;
            ComPtr<IDirect3DSurface9> screenDepth;
            D3DSURFACE_DESC description{};
            D3DVIEWPORT9 viewport{};
            if (FAILED(device->GetRenderTarget(0, &screen)) || FAILED(screen->GetDesc(&description)) ||
                FAILED(device->GetViewport(&viewport)) || !PrepareSmoothTarget(device, description))
            {
                DrawScene(device, camera);
                return;
            }
            device->GetDepthStencilSurface(&screenDepth);

            // Setting a target also resets the viewport to the whole surface.
            device->SetRenderTarget(0, gSmooth->color.Get());
            device->SetDepthStencilSurface(gSmooth->depth.Get());
            DrawScene(device, camera);
            device->SetRenderTarget(0, screen.Get());
            device->SetDepthStencilSurface(screenDepth.Get());
            device->SetViewport(&viewport);
            if (FAILED(device->StretchRect(gSmooth->color.Get(), nullptr, screen.Get(), nullptr, D3DTEXF_NONE)))
            {
                log::Warning("Map prototype: the smooth picture couldn't be copied to the screen");
                gSmoothFailed = true;
                ReleaseSmoothTarget();
                DrawScene(device, camera);
            }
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
            device->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1);
            device->SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_DIFFUSE);
            device->SetTextureStageState(0, D3DTSS_RESULTARG, D3DTA_CURRENT);
            device->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
            device->SetTextureStageState(1, D3DTSS_ALPHAOP, D3DTOP_DISABLE);

            constexpr std::pair<D3DRENDERSTATETYPE, DWORD> kStates[] = {
                {D3DRS_LIGHTING, FALSE},          {D3DRS_ZENABLE, D3DZB_TRUE},
                {D3DRS_ZWRITEENABLE, TRUE},       {D3DRS_ZFUNC, D3DCMP_LESSEQUAL},
                {D3DRS_CULLMODE, D3DCULL_NONE},   {D3DRS_ALPHABLENDENABLE, FALSE},
                {D3DRS_ALPHATESTENABLE, FALSE},
                {D3DRS_FOGENABLE, FALSE},         {D3DRS_SPECULARENABLE, FALSE},
                {D3DRS_STENCILENABLE, FALSE},     {D3DRS_SCISSORTESTENABLE, FALSE},
                {D3DRS_CLIPPING, TRUE},           {D3DRS_CLIPPLANEENABLE, 0},
                {D3DRS_FILLMODE, D3DFILL_SOLID},  {D3DRS_COLORWRITEENABLE, 0x0F},
                {D3DRS_SRGBWRITEENABLE, FALSE},   {D3DRS_DEPTHBIAS, 0},
                {D3DRS_SLOPESCALEDEPTHBIAS, 0},   {D3DRS_VERTEXBLEND, D3DVBF_DISABLE},
                {D3DRS_INDEXEDVERTEXBLENDENABLE, FALSE}, {D3DRS_WRAP0, 0},
                {D3DRS_MULTISAMPLEANTIALIAS, TRUE},      {D3DRS_MULTISAMPLEMASK, 0xFFFFFFFF},
            };
            for (const auto& [state, value] : kStates)
            {
                device->SetRenderState(state, value);
            }

            // The pictures stay sharp in the tilted view.
            D3DCAPS9 caps{};
            device->GetDeviceCaps(&caps);
            const bool anisotropic = (caps.TextureFilterCaps & D3DPTFILTERCAPS_MINFANISOTROPIC) != 0;
            const std::pair<D3DSAMPLERSTATETYPE, DWORD> samplerStates[] = {
                {D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP},
                {D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP},
                {D3DSAMP_MAGFILTER, D3DTEXF_LINEAR},
                {D3DSAMP_MINFILTER, anisotropic ? D3DTEXF_ANISOTROPIC : D3DTEXF_LINEAR},
                {D3DSAMP_MIPFILTER, D3DTEXF_LINEAR},
                {D3DSAMP_MAXANISOTROPY, std::clamp<DWORD>(caps.MaxAnisotropy, 1, 8)},
                {D3DSAMP_MIPMAPLODBIAS, 0},
                {D3DSAMP_MAXMIPLEVEL, 0},
                {D3DSAMP_SRGBTEXTURE, FALSE},
            };
            for (const auto& [state, value] : samplerStates)
            {
                device->SetSamplerState(0, state, value);
            }

            const Pass land[] = {
                {Layer::Sea, gScene->sea.Get()},
                {Layer::Ground, gScene->land.Get()},
                {Layer::Water},
                {Layer::Buildings},
                {Layer::Details},
            };
            // Edges first: where roads meet, the road of one covers the edge of the other.
            constexpr Pass kRoads[] = {
                {Layer::RoadEdges, nullptr, 0.0040f},
                {Layer::Roads, nullptr, 0.0055f},
                {Layer::HighwayEdges, nullptr, 0.0060f},
                {Layer::Highways, nullptr, 0.0070f},
            };
            constexpr Pass kWideRoads[] = {
                {Layer::RoadEdges},
                {Layer::FarRoads, nullptr, 0.0055f},
                {Layer::FarHighways, nullptr, 0.0070f},
            };
            gTrianglesDrawn = 0;
            const auto draw = [&](std::span<const Pass> passes)
            {
                for (const Pass& pass : passes)
                {
                    DrawLayer(device, camera, pass);
                }
            };
            draw(land);
            draw(camera.distance > kWideRoadsFrom ? std::span<const Pass>(kWideRoads) : std::span<const Pass>(kRoads));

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
            DrawSmoothScene(device, camera);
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
            ReleaseSmoothTarget();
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
        plugin::Events::d3dLostEvent += [] { ReleaseSmoothTarget(); };
        plugin::Events::shutdownRwEvent += []
        {
            ReleaseSmoothTarget();
            gScene.reset();
        };
    }
}
