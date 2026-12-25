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
        // Written by the research script: a header, two grids of heights, a picture of the light on the land, then
        // square tiles. A tile keeps all layers of its place in one pair of buffers, so the whole map is a few
        // hundred tiles instead of thousands of pieces. The colors belong to the corners of the triangles: like the
        // map of GTA 6, this one is drawn from shapes, so its borders stay sharp however near the camera is.

        constexpr std::uint32_t kVersion = 4;
        // The light covers a square with this side, centered on the middle of the map.
        constexpr float kLightSide = 6144.0f;

        struct FileHeader
        {
            char magic[4];
            std::uint32_t version;
            std::uint32_t tileCount;
            std::uint32_t waterColor;
            std::uint32_t gridSide; // cells along one side of a grid
            float gridCell;         // meters
        };

        struct PictureHeader
        {
            std::uint32_t format; // always 1: one byte per pixel, a shade of gray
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
            Decks, // bridges and upper streets
            Water, // lakes and pools above the sea
            Buildings,
            Sea,
            Cliffs, // steep land, with its light in the colors: see DrawScene
            Tracks, // dirt roads and railways
            Roads,
            HighwayEdges,
            Highways,
            Stripes,  // along the lanes of highways
            Lines,    // between the lanes of streets, and the sleepers of railways
            FarRoads, // wider roads for the view of the whole state
            FarHighways,
            Tunnels, // dashes on the land above them
            Count,
        };
        constexpr std::size_t kLayerCount = static_cast<std::size_t>(Layer::Count);

        // Every place exists three times: with all of its details, simplified for the view from above, and as large
        // shapes for the view of the whole state.
        enum class Detail : std::uint32_t
        {
            Full,
            Simple,
            Far,
            Count,
        };

        struct TileHeader
        {
            Detail detail;
            float low[3];
            float high[3];
            std::uint32_t vertexCount;
            std::uint32_t indexCount;
            std::uint32_t partCount;
        };

        // The piece of the buffers that belongs to one layer. A layer with too many corners for 16-bit
        // indices has several parts. The parts of a tile are sorted by layer.
        struct Part
        {
            Layer layer;
            std::uint32_t firstVertex;
            std::uint32_t vertexCount;
            std::uint32_t firstIndex;
            std::uint32_t indexCount;
        };

        struct Tile
        {
            TileHeader header{};
            std::vector<Part> parts;
            // The parts of layer n are those from firstPart[n] up to firstPart[n + 1].
            std::array<std::uint32_t, kLayerCount + 1> firstPart{};
            ComPtr<IDirect3DVertexBuffer9> vertices;
            ComPtr<IDirect3DIndexBuffer9> indices;
        };

        // Bridges, pylons and cranes are made of thin bars. The game draws them as flat sheets with holes in the
        // picture, and so does the map: a corner of a sheet knows its place in the pattern of the bars.
        struct BarVertex
        {
            float x, y, z;
            std::uint32_t color;
            float u, v;
        };
        constexpr DWORD kBarFormat = D3DFVF_XYZ | D3DFVF_DIFFUSE | D3DFVF_TEX1;

        struct BarHeader
        {
            float low[3];
            float high[3];
            std::uint32_t vertexCount;
            std::uint32_t indexCount;
            std::uint32_t partCount;
        };

        struct BarPart
        {
            std::uint32_t pattern;
            std::uint32_t firstVertex;
            std::uint32_t vertexCount;
            std::uint32_t firstIndex;
            std::uint32_t indexCount;
        };

        struct BarTile
        {
            BarHeader header{};
            std::vector<BarPart> parts;
            ComPtr<IDirect3DVertexBuffer9> vertices;
            ComPtr<IDirect3DIndexBuffer9> indices;
        };

        // Heights on a square grid, blended between the middles of the cells.
        struct HeightGrid
        {
            int side = 0;
            float cell = 0.0f;
            std::vector<float> values;

            float At(float x, float y) const
            {
                const float limit = static_cast<float>(side) - 1.001f;
                const float gx = std::clamp(x / cell + (side - 1) * 0.5f, 0.0f, limit);
                const float gy = std::clamp(y / cell + (side - 1) * 0.5f, 0.0f, limit);
                const int ix = static_cast<int>(gx);
                const int iy = static_cast<int>(gy);
                const float* row = values.data() + static_cast<std::ptrdiff_t>(iy) * side + ix;
                const float fx = gx - ix;
                return std::lerp(std::lerp(row[0], row[1], fx), std::lerp(row[side], row[side + 1], fx), gy - iy);
            }
        };

        struct Scene
        {
            std::uint32_t waterColor = 0;
            HeightGrid ground;
            HeightGrid obstacles; // the tallest things, with slopes around them: see MakeCamera
            ComPtr<IDirect3DTexture9> light;
            std::vector<Tile> tiles;
            std::vector<ComPtr<IDirect3DTexture9>> patterns; // how solid the bars are at each point
            std::vector<BarTile> bars;
        };

        // --- The camera -------------------------------------------------------------------------

        constexpr float kFieldOfView = 35.0f * 3.14159265f / 180.0f;
        constexpr float kNearest = 280.0f;
        constexpr float kFarthest = 9600.0f;
        // The map is flat above the first distance and fully tilted below the second one.
        constexpr float kFlatFrom = 3200.0f;
        constexpr float kTiltedFrom = 550.0f;
        constexpr float kFullTilt = 56.0f * 3.14159265f / 180.0f;
        // The camera stays at least this high above everything near it.
        constexpr float kClearance = 16.0f;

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
        // What the last frame drew.
        std::uint32_t gTrianglesDrawn = 0;
        std::uint32_t gDrawCalls = 0;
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

        // --- Loading ----------------------------------------------------------------------------

        // Reads a picture with one byte per pixel and all of its smaller levels.
        ComPtr<IDirect3DTexture9> LoadPicture(IDirect3DDevice9* device, std::ifstream& file, D3DFORMAT format)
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
            if (FAILED(device->CreateTexture(size, size, header.levels - skipped, 0, format, D3DPOOL_MANAGED, &texture,
                                             nullptr)))
            {
                log::Error("Map prototype: no memory for a picture of {}x{}", size, size);
                return nullptr;
            }
            for (std::uint32_t level = 0; level < header.levels; ++level)
            {
                const std::uint32_t pixels = std::max(1u, header.size >> level);
                if (level < skipped)
                {
                    file.seekg(static_cast<std::streamoff>(pixels) * pixels, std::ios::cur);
                    continue;
                }
                D3DLOCKED_RECT locked{};
                if (FAILED(texture->LockRect(level - skipped, &locked, nullptr, 0)))
                {
                    return nullptr;
                }
                for (std::uint32_t row = 0; row < pixels; ++row)
                {
                    file.read(static_cast<char*>(locked.pBits) + static_cast<std::ptrdiff_t>(row) * locked.Pitch, pixels);
                }
                texture->UnlockRect(level - skipped);
            }
            return texture;
        }

        HeightGrid LoadGrid(std::ifstream& file, const FileHeader& header)
        {
            HeightGrid grid{static_cast<int>(header.gridSide), header.gridCell, {}};
            grid.values.resize(static_cast<std::size_t>(header.gridSide) * header.gridSide);
            file.read(reinterpret_cast<char*>(grid.values.data()),
                      static_cast<std::streamsize>(grid.values.size() * sizeof(float)));
            return grid;
        }

        // Managed buffers survive Alt+Tab and a change of resolution without extra work.
        bool LoadBuffers(IDirect3DDevice9* device, std::ifstream& file, UINT vertexBytes, DWORD vertexFormat,
                         ComPtr<IDirect3DVertexBuffer9>& vertices, UINT indexCount, ComPtr<IDirect3DIndexBuffer9>& indices)
        {
            void* memory = nullptr;
            if (FAILED(device->CreateVertexBuffer(vertexBytes, D3DUSAGE_WRITEONLY, vertexFormat, D3DPOOL_MANAGED,
                                                  &vertices, nullptr)) ||
                FAILED(vertices->Lock(0, 0, &memory, 0)))
            {
                log::Error("Map prototype: no memory for vertices");
                return false;
            }
            file.read(static_cast<char*>(memory), vertexBytes);
            vertices->Unlock();
            const UINT indexBytes = indexCount * sizeof(std::uint16_t);
            if (FAILED(device->CreateIndexBuffer(indexBytes, D3DUSAGE_WRITEONLY, D3DFMT_INDEX16, D3DPOOL_MANAGED,
                                                 &indices, nullptr)) ||
                FAILED(indices->Lock(0, 0, &memory, 0)))
            {
                log::Error("Map prototype: no memory for triangles");
                return false;
            }
            file.read(static_cast<char*>(memory), indexBytes);
            indices->Unlock();
            return true;
        }

        constexpr std::uint32_t kMostParts = 1000;

        std::optional<Tile> LoadTile(IDirect3DDevice9* device, std::ifstream& file)
        {
            Tile tile;
            TileHeader& header = tile.header;
            if (!file.read(reinterpret_cast<char*>(&header), sizeof(header)) || header.detail >= Detail::Count ||
                header.partCount > kMostParts)
            {
                log::Error("Map prototype: the scene file is damaged");
                return std::nullopt;
            }
            tile.parts.resize(header.partCount);
            file.read(reinterpret_cast<char*>(tile.parts.data()),
                      static_cast<std::streamsize>(tile.parts.size() * sizeof(Part)));
            for (std::size_t layer = 0; layer <= kLayerCount; ++layer)
            {
                tile.firstPart[layer] = static_cast<std::uint32_t>(
                    std::count_if(tile.parts.begin(), tile.parts.end(),
                                  [layer](const Part& part) { return static_cast<std::size_t>(part.layer) < layer; }));
            }

            if (!LoadBuffers(device, file, header.vertexCount * sizeof(Vertex), kVertexFormat, tile.vertices,
                             header.indexCount, tile.indices))
            {
                return std::nullopt;
            }
            return tile;
        }

        bool LoadBars(IDirect3DDevice9* device, std::ifstream& file, Scene& scene)
        {
            std::uint32_t patterns = 0;
            file.read(reinterpret_cast<char*>(&patterns), sizeof(patterns));
            for (std::uint32_t i = 0; i < patterns && file; ++i)
            {
                scene.patterns.push_back(LoadPicture(device, file, D3DFMT_A8));
                if (!scene.patterns.back())
                {
                    return false;
                }
            }
            std::uint32_t tiles = 0;
            file.read(reinterpret_cast<char*>(&tiles), sizeof(tiles));
            for (std::uint32_t i = 0; i < tiles; ++i)
            {
                BarTile& tile = scene.bars.emplace_back();
                BarHeader& header = tile.header;
                if (!file.read(reinterpret_cast<char*>(&header), sizeof(header)) || header.partCount > kMostParts)
                {
                    log::Error("Map prototype: the scene file is damaged");
                    return false;
                }
                tile.parts.resize(header.partCount);
                file.read(reinterpret_cast<char*>(tile.parts.data()),
                          static_cast<std::streamsize>(tile.parts.size() * sizeof(BarPart)));
                if (std::ranges::any_of(tile.parts, [&](const BarPart& part) { return part.pattern >= patterns; }) ||
                    !LoadBuffers(device, file, header.vertexCount * sizeof(BarVertex), kBarFormat, tile.vertices,
                                 header.indexCount, tile.indices))
                {
                    return false;
                }
            }
            return true;
        }

        // For comparing test results: the speed means nothing without the video card and the resolution.
        void LogVideoCard(IDirect3DDevice9* device)
        {
            ComPtr<IDirect3D9> direct3d;
            D3DDEVICE_CREATION_PARAMETERS created{};
            D3DADAPTER_IDENTIFIER9 card{};
            if (SUCCEEDED(device->GetDirect3D(&direct3d)) && SUCCEEDED(device->GetCreationParameters(&created)) &&
                SUCCEEDED(direct3d->GetAdapterIdentifier(created.AdapterOrdinal, 0, &card)))
            {
                log::Info("Map prototype: {} at {}x{}", card.Description, static_cast<int>(SCREEN_WIDTH),
                          static_cast<int>(SCREEN_HEIGHT));
            }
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
            scene.ground = LoadGrid(file, header);
            scene.obstacles = LoadGrid(file, header);
            scene.light = LoadPicture(device, file, D3DFMT_L8);
            if (!scene.light)
            {
                log::Error("Map prototype: the light of the map couldn't be loaded");
                return false;
            }
            scene.tiles.reserve(header.tileCount);
            for (std::uint32_t i = 0; i < header.tileCount; ++i)
            {
                std::optional<Tile> tile = LoadTile(device, file);
                if (!tile)
                {
                    return false;
                }
                scene.tiles.push_back(std::move(*tile));
            }
            // The map is complete without them, so a video card that can't show them is no reason to give up.
            if (!LoadBars(device, file, scene))
            {
                log::Warning("Map prototype: bridges and masts stay without their bars");
                scene.bars.clear();
            }
            if (!file)
            {
                log::Error("Map prototype: the scene file ends early");
                return false;
            }

            const double megabytes = static_cast<double>(file.tellg()) / (1024.0 * 1024.0);
            gScene = std::move(scene);
            log::Info("Map prototype: {} tiles, {:.1f} MB, loaded in {} ms", header.tileCount, megabytes,
                      std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - start).count());
            LogVideoCard(device);
            return true;
        }

        // The closer the camera, the more it tilts. Even steps of zoom are even steps of the logarithm.
        float TiltFor(float distance)
        {
            const float t = std::clamp(std::log(kFlatFrom / distance) / std::log(kFlatFrom / kTiltedFrom), 0.0f, 1.0f);
            return kFullTilt * t * t * (3.0f - 2.0f * t);
        }

        // --- Drawing ----------------------------------------------------------------------------

        // A side of the space that the camera sees: a point is on the inner side when x*X + y*Y + z*Z + w >= 0.
        struct Plane
        {
            float x, y, z, w;
        };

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
            std::array<Plane, 6> sides;
        };

        // The sides of the view follow from the matrix: a point is on the screen while -w <= x <= w,
        // -w <= y <= w and 0 <= z <= w after the projection.
        std::array<Plane, 6> SidesOf(const std::array<float, 16>& m)
        {
            const auto side = [&m](int column, float sign, float whole)
            {
                const auto part = [&](int row) { return m[row * 4 + column] * sign + m[row * 4 + 3] * whole; };
                return Plane{part(0), part(1), part(2), part(3)};
            };
            return {side(0, 1.0f, 1.0f),  side(0, -1.0f, 1.0f), side(1, 1.0f, 1.0f),
                    side(1, -1.0f, 1.0f), side(2, 1.0f, 0.0f),  side(2, -1.0f, 1.0f)};
        }

        Camera MakeCamera(const View& view, float ground, float aspect)
        {
            const float st = std::sin(view.tilt);
            const float ct = std::cos(view.tilt);
            const float sy = std::sin(view.turn);
            const float cy = std::cos(view.turn);
            const Vector target{view.x, view.y, ground};
            Camera camera{};
            camera.eye = {view.x - sy * st * view.distance, view.y - cy * st * view.distance, ground + ct * view.distance};

            // The camera never passes through a tower or a hill: it climbs over them and keeps looking at the
            // same place. The grid of obstacles has wide slopes around everything tall, so the climb starts early
            // and goes smoothly.
            camera.eye.z = std::max(camera.eye.z, gScene->obstacles.At(camera.eye.x, camera.eye.y) + kClearance);

            const Vector look{target.x - camera.eye.x, target.y - camera.eye.y, target.z - camera.eye.z};
            const float length = std::sqrt(Dot(look, look));
            const Vector forward{look.x / length, look.y / length, look.z / length};
            const Vector right{cy, -sy, 0.0f};
            const Vector up = Cross(right, forward);
            camera.right = right;
            camera.up = up;
            camera.forward = forward;
            camera.distance = length;

            const float viewRows[16] = {
                right.x, up.x, forward.x, 0.0f,
                right.y, up.y, forward.y, 0.0f,
                right.z, up.z, forward.z, 0.0f,
                -Dot(right, camera.eye), -Dot(up, camera.eye), -Dot(forward, camera.eye), 1.0f,
            };
            const float nearPlane = length * 0.04f;
            const float farPlane = length * 4.0f + 6000.0f;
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
            camera.sides = SidesOf(camera.combined);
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

        // A tile is out of view when it lies behind one of the sides. One corner is enough to know: the one
        // that lies farthest to the inside.
        bool InView(const Camera& camera, const float (&low)[3], const float (&high)[3])
        {
            for (const Plane& side : camera.sides)
            {
                const float x = side.x > 0.0f ? high[0] : low[0];
                const float y = side.y > 0.0f ? high[1] : low[1];
                const float z = side.z > 0.0f ? high[2] : low[2];
                if (side.x * x + side.y * y + side.z * z + side.w < 0.0f)
                {
                    return false;
                }
            }
            return true;
        }

        // How a layer uses the depth buffer.
        enum class Depth
        {
            Write,
            Test, // hidden by what is nearer, hides nothing itself
        };

        // Which pixels a layer may fill.
        enum class Area
        {
            Everywhere,
            Land,   // everywhere, and remembers where the land is seen
            OnLand, // only where the land is seen, and every pixel once
        };

        struct Pass
        {
            Layer layer;
            Detail detail = Detail::Full;
            bool lit = false;    // by the light map, which belongs to flat things: walls carry their own shade
            float shift = 0.0f;  // how much nearer the layer counts as, in meters
            float opacity = 1.0f;
            Depth depth = Depth::Write;
            Area area = Area::Everywhere;
        };

        // Roads lie almost exactly on the ground, so the depth buffer can't tell which one is on top. A layer
        // with a shift is drawn in its place but compared as if it were nearer. The shift stays below the height
        // of a bridge, or the road under it would show through.
        void SetShift(IDirect3DDevice9* device, const Camera& camera, float shift)
        {
            // The simplified ground of the far view follows the real one less exactly.
            const float meters = shift * std::min(1.0f + camera.distance / 1500.0f, 2.4f);
            D3DMATRIX projection = camera.projection;
            projection.m[3][2] *= 1.0f + meters / camera.distance;
            device->SetTransform(D3DTS_PROJECTION, &projection);
        }

        // The light lies over the map from above: placed by the world position instead of coordinates in the
        // vertices. Direct3D gives the position as the camera sees it, so the matrix undoes the view first.
        void PlaceLight(IDirect3DDevice9* device, const Camera& camera)
        {
            constexpr float kScale = 1.0f / kLightSide;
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
        }

        // The color of a layer comes from its corners. On flat things the light changes it.
        void SetSurface(IDirect3DDevice9* device, const Pass& pass)
        {
            device->SetTexture(0, pass.lit ? gScene->light.Get() : nullptr);
            // A half in the light map leaves the color as it is, more is brighter.
            device->SetTextureStageState(0, D3DTSS_COLOROP, pass.lit ? D3DTOP_MODULATE2X : D3DTOP_SELECTARG1);

            const bool transparent = pass.opacity < 1.0f || pass.layer == Layer::Tunnels;
            device->SetRenderState(D3DRS_ALPHABLENDENABLE, transparent);
            device->SetRenderState(D3DRS_TEXTUREFACTOR, D3DCOLOR_ARGB(static_cast<int>(pass.opacity * 255.0f), 0, 0, 0));
            device->SetRenderState(D3DRS_ZWRITEENABLE, pass.depth == Depth::Write);

            device->SetRenderState(D3DRS_STENCILENABLE, pass.area != Area::Everywhere);
            const bool marks = pass.area == Area::Land;
            device->SetRenderState(D3DRS_STENCILFUNC, marks ? D3DCMP_ALWAYS : D3DCMP_EQUAL);
            device->SetRenderState(D3DRS_STENCILPASS, marks ? D3DSTENCILOP_REPLACE : D3DSTENCILOP_INCRSAT);
        }

        void DrawLayer(IDirect3DDevice9* device, const Camera& camera, const Pass& pass,
                       std::span<const Tile* const> tiles)
        {
            SetSurface(device, pass);
            SetShift(device, camera, pass.shift);
            const std::size_t layer = static_cast<std::size_t>(pass.layer);
            for (const Tile* tile : tiles)
            {
                const std::uint32_t first = tile->firstPart[layer];
                const std::uint32_t end = tile->firstPart[layer + 1];
                if (first == end)
                {
                    continue;
                }
                device->SetStreamSource(0, tile->vertices.Get(), 0, sizeof(Vertex));
                device->SetIndices(tile->indices.Get());
                for (std::uint32_t i = first; i < end; ++i)
                {
                    const Part& part = tile->parts[i];
                    const UINT triangles = part.indexCount / 3;
                    device->DrawIndexedPrimitive(D3DPT_TRIANGLELIST, static_cast<INT>(part.firstVertex), 0,
                                                 part.vertexCount, part.firstIndex, triangles);
                    gTrianglesDrawn += triangles;
                    ++gDrawCalls;
                }
            }
        }

        // The sheets of bars take their holes from a picture. Far away the bars of its smaller levels melt into an
        // even haze, so they never flicker.
        void DrawBars(IDirect3DDevice9* device, const Camera& camera)
        {
            device->SetFVF(kBarFormat);
            device->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
            device->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1);
            device->SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_TEXTURE);
            device->SetTextureStageState(0, D3DTSS_TEXCOORDINDEX, 0);
            device->SetTextureStageState(0, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE);
            device->SetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_WRAP);
            device->SetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_WRAP);
            device->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
            device->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
            device->SetRenderState(D3DRS_STENCILENABLE, FALSE);
            SetShift(device, camera, 0.4f);
            for (const BarTile& tile : gScene->bars)
            {
                if (!InView(camera, tile.header.low, tile.header.high))
                {
                    continue;
                }
                device->SetStreamSource(0, tile.vertices.Get(), 0, sizeof(BarVertex));
                device->SetIndices(tile.indices.Get());
                for (const BarPart& part : tile.parts)
                {
                    const UINT triangles = part.indexCount / 3;
                    device->SetTexture(0, gScene->patterns[part.pattern].Get());
                    device->DrawIndexedPrimitive(D3DPT_TRIANGLELIST, static_cast<INT>(part.firstVertex), 0,
                                                 part.vertexCount, part.firstIndex, triangles);
                    gTrianglesDrawn += triangles;
                    ++gDrawCalls;
                }
            }
        }

        // How long the video card works on the map. Its answer comes a few frames later, so only one
        // measurement is on its way at a time.
        struct GpuClock
        {
            ComPtr<IDirect3DQuery9> disjoint;
            ComPtr<IDirect3DQuery9> frequency;
            ComPtr<IDirect3DQuery9> begin;
            ComPtr<IDirect3DQuery9> end;
            bool waiting = false;
            bool running = false;
            float milliseconds = 0.0f;

            void Start(IDirect3DDevice9* device)
            {
                if (!disjoint && (FAILED(device->CreateQuery(D3DQUERYTYPE_TIMESTAMPDISJOINT, &disjoint)) ||
                                  FAILED(device->CreateQuery(D3DQUERYTYPE_TIMESTAMPFREQ, &frequency)) ||
                                  FAILED(device->CreateQuery(D3DQUERYTYPE_TIMESTAMP, &begin)) ||
                                  FAILED(device->CreateQuery(D3DQUERYTYPE_TIMESTAMP, &end))))
                {
                    disjoint.Reset();
                    return;
                }
                if (waiting)
                {
                    BOOL interrupted = FALSE;
                    UINT64 ticks = 0;
                    UINT64 from = 0;
                    UINT64 to = 0;
                    if (disjoint->GetData(&interrupted, sizeof(interrupted), 0) != S_OK ||
                        frequency->GetData(&ticks, sizeof(ticks), 0) != S_OK ||
                        begin->GetData(&from, sizeof(from), 0) != S_OK || end->GetData(&to, sizeof(to), 0) != S_OK)
                    {
                        return;
                    }
                    waiting = false;
                    if (!interrupted && ticks > 0)
                    {
                        const float measured = static_cast<float>(static_cast<double>(to - from) * 1000.0 / ticks);
                        milliseconds = milliseconds > 0.0f ? std::lerp(milliseconds, measured, 0.1f) : measured;
                    }
                }
                disjoint->Issue(D3DISSUE_BEGIN);
                begin->Issue(D3DISSUE_END);
                running = true;
            }

            void Stop()
            {
                if (running)
                {
                    end->Issue(D3DISSUE_END);
                    frequency->Issue(D3DISSUE_END);
                    disjoint->Issue(D3DISSUE_END);
                    running = false;
                    waiting = true;
                }
            }
        };
        GpuClock gGpu;

        // --- Smooth edges -----------------------------------------------------------------------

        // Straight lines of roads and roofs need several samples per pixel, whatever the player chose for the
        // game. The map is drawn into its own surface and copied to the screen, which merges the samples.
        struct SmoothTarget
        {
            ComPtr<IDirect3DSurface9> color;
            ComPtr<IDirect3DSurface9> depth;
            UINT width = 0;
            UINT height = 0;
            int samples = 0;
            // The view that the surface shows. While the camera stands still, one drawing serves many frames.
            std::optional<std::array<float, 16>> shown;
        };
        std::optional<SmoothTarget> gSmooth;
        bool gSmoothFailed = false;
        // The most samples to try, and the time on the video card at which half of them must do.
        int gMostSamples = 8;
        constexpr float kSlowGpuMilliseconds = 5.0f;

        // Every state of the device as the game left it.
        ComPtr<IDirect3DStateBlock9> gGameStates;

        // These live in video memory: Direct3D can't restart while they exist.
        void ReleaseVideoMemory()
        {
            gSmooth.reset();
            gGpu = {};
            gGameStates.Reset();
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
            for (int samples = gMostSamples; samples >= 2; samples /= 2)
            {
                SmoothTarget target;
                target.width = screen.Width;
                target.height = screen.Height;
                target.samples = samples;
                const auto type = static_cast<D3DMULTISAMPLE_TYPE>(samples);
                if (SUCCEEDED(device->CreateRenderTarget(screen.Width, screen.Height, screen.Format, type, 0, FALSE,
                                                         &target.color, nullptr)) &&
                    SUCCEEDED(device->CreateDepthStencilSurface(screen.Width, screen.Height, D3DFMT_D24S8, type, 0,
                                                                TRUE, &target.depth, nullptr)))
                {
                    log::Info("Map prototype: smooth edges with {} samples", samples);
                    gSmooth = std::move(target);
                    return true;
                }
            }
            log::Warning("Map prototype: no smooth edges on this video card");
            gSmoothFailed = true;
            return false;
        }

        // A slow video card gets fewer samples instead of fewer frames.
        void AdaptSmoothness()
        {
            if (gSmooth && gSmooth->samples > 2 && gGpu.milliseconds > kSlowGpuMilliseconds)
            {
                log::Info("Map prototype: {:.1f} ms on the video card with {} samples, trying fewer",
                          gGpu.milliseconds, gSmooth->samples);
                gMostSamples = gSmooth->samples / 2;
                ReleaseVideoMemory();
            }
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

            if (gSmooth->shown != camera.combined)
            {
                // Setting a target also resets the viewport to the whole surface.
                device->SetRenderTarget(0, gSmooth->color.Get());
                device->SetDepthStencilSurface(gSmooth->depth.Get());
                DrawScene(device, camera);
                device->SetRenderTarget(0, screen.Get());
                device->SetDepthStencilSurface(screenDepth.Get());
                device->SetViewport(&viewport);
                gSmooth->shown = camera.combined;
            }
            if (FAILED(device->StretchRect(gSmooth->color.Get(), nullptr, screen.Get(), nullptr, D3DTEXF_NONE)))
            {
                log::Warning("Map prototype: the smooth picture couldn't be copied to the screen");
                gSmoothFailed = true;
                ReleaseVideoMemory();
                DrawScene(device, camera);
            }
        }

        // The states that all layers share.
        void SetStates(IDirect3DDevice9* device, const Camera& camera)
        {
            constexpr D3DMATRIX kIdentity{{{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}}};
            device->SetTransform(D3DTS_WORLD, &kIdentity);
            device->SetTransform(D3DTS_VIEW, &camera.view);
            device->SetVertexShader(nullptr);
            device->SetPixelShader(nullptr);
            device->SetFVF(kVertexFormat);

            constexpr std::pair<D3DRENDERSTATETYPE, DWORD> kStates[] = {
                {D3DRS_LIGHTING, FALSE},          {D3DRS_SHADEMODE, D3DSHADE_GOURAUD},
                {D3DRS_ZENABLE, D3DZB_TRUE},      {D3DRS_ZFUNC, D3DCMP_LESSEQUAL},
                {D3DRS_CULLMODE, D3DCULL_NONE},   {D3DRS_ALPHATESTENABLE, FALSE},
                {D3DRS_SRCBLEND, D3DBLEND_SRCALPHA}, {D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA},
                {D3DRS_BLENDOP, D3DBLENDOP_ADD},  {D3DRS_SEPARATEALPHABLENDENABLE, FALSE},
                {D3DRS_FOGENABLE, FALSE},         {D3DRS_SPECULARENABLE, FALSE},
                {D3DRS_STENCILENABLE, FALSE},     {D3DRS_SCISSORTESTENABLE, FALSE},
                {D3DRS_STENCILREF, 1},            {D3DRS_STENCILMASK, 0xFF},
                {D3DRS_STENCILWRITEMASK, 0xFF},   {D3DRS_STENCILFAIL, D3DSTENCILOP_KEEP},
                {D3DRS_STENCILZFAIL, D3DSTENCILOP_KEEP}, {D3DRS_TWOSIDEDSTENCILMODE, FALSE},
                {D3DRS_CLIPPING, TRUE},           {D3DRS_CLIPPLANEENABLE, 0},
                {D3DRS_FILLMODE, D3DFILL_SOLID},  {D3DRS_COLORWRITEENABLE, 0x0F},
                {D3DRS_SRGBWRITEENABLE, FALSE},   {D3DRS_DEPTHBIAS, 0},
                {D3DRS_SLOPESCALEDEPTHBIAS, 0},   {D3DRS_VERTEXBLEND, D3DVBF_DISABLE},
                {D3DRS_INDEXEDVERTEXBLENDENABLE, FALSE}, {D3DRS_WRAP0, 0}, {D3DRS_WRAP1, 0},
                {D3DRS_MULTISAMPLEANTIALIAS, TRUE},      {D3DRS_MULTISAMPLEMASK, 0xFFFFFFFF},
            };
            for (const auto& [state, value] : kStates)
            {
                device->SetRenderState(state, value);
            }

            // The light stays sharp in the tilted view.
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
            constexpr std::pair<D3DTEXTURESTAGESTATETYPE, DWORD> kStageStates[] = {
                {D3DTSS_COLORARG1, D3DTA_DIFFUSE}, {D3DTSS_COLORARG2, D3DTA_TEXTURE},
                // Opacity: that of the vertices times that of the layer.
                {D3DTSS_ALPHAOP, D3DTOP_MODULATE}, {D3DTSS_ALPHAARG1, D3DTA_DIFFUSE},
                {D3DTSS_ALPHAARG2, D3DTA_TFACTOR}, {D3DTSS_RESULTARG, D3DTA_CURRENT},
            };
            for (const auto& [state, value] : kStageStates)
            {
                device->SetTextureStageState(0, state, value);
            }
            device->SetTexture(1, nullptr);
            device->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
            device->SetTextureStageState(1, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
            PlaceLight(device, camera);
        }

        bool HasStencil(IDirect3DDevice9* device)
        {
            ComPtr<IDirect3DSurface9> depth;
            D3DSURFACE_DESC description{};
            return SUCCEEDED(device->GetDepthStencilSurface(&depth)) && SUCCEEDED(depth->GetDesc(&description)) &&
                   description.Format == D3DFMT_D24S8;
        }

        void DrawScene(IDirect3DDevice9* device, const Camera& camera)
        {
            // Remembers every state of the device and puts it back, so RenderWare's own record stays true. Making the
            // record takes long, filling it again does not, so one is enough for all frames.
            if (FAILED(gGameStates ? gGameStates->Capture() : device->CreateStateBlock(D3DSBT_ALL, &gGameStates)))
            {
                return;
            }
            const bool stencil = HasStencil(device);
            device->Clear(0, nullptr, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER | (stencil ? D3DCLEAR_STENCIL : 0),
                          gScene->waterColor, 1.0f, 0);
            SetStates(device, camera);

            std::array<std::vector<const Tile*>, static_cast<std::size_t>(Detail::Count)> visible;
            for (const Tile& tile : gScene->tiles)
            {
                if (InView(camera, tile.header.low, tile.header.high))
                {
                    visible[static_cast<std::size_t>(tile.header.detail)].push_back(&tile);
                }
            }

            // Thin things break up into flickering dots when they get narrower than a pixel, so each of them
            // fades out before that. From high above wide roads without edges take over.
            const auto fadeOut = [&camera](float from, float to)
            { return std::clamp((to - camera.distance) / (to - from), 0.0f, 1.0f); };
            const float thin = fadeOut(800.0f, 1800.0f);
            const float lines = fadeOut(500.0f, 800.0f);
            const float stripes = fadeOut(1600.0f, 2800.0f);
            const float wide = 1.0f - fadeOut(3200.0f, 4000.0f);
            const float narrow = wide < 1.0f ? 1.0f : 0.0f;
            // A road behind the edge of a hill or in a cutting shines through the land, as long as no more than
            // this many meters of it are in the way. Its line stays whole from every side.
            constexpr float kHillShift = 40.0f;
            const float hidden = stencil ? 0.4f * narrow : 0.0f;
            constexpr float kSimpleFrom = 1500.0f;
            constexpr float kFarFrom = 3600.0f;
            const Detail detail = camera.distance > kFarFrom      ? Detail::Far
                                  : camera.distance > kSimpleFrom ? Detail::Simple
                                                                  : Detail::Full;

            // Tall things first: what they hide is then skipped by the video card. Edges before roads: where roads
            // meet, the road of one covers the edge of the other. Things with holes last.
            const Pass passes[] = {
                {.layer = Layer::Buildings, .detail = detail},
                {.layer = Layer::Decks, .detail = detail, .lit = true},
                {.layer = Layer::Ground, .detail = detail, .lit = true,
                 .area = stencil ? Area::Land : Area::Everywhere},
                // The light lies over the map from above, so it would be smeared down a steep face.
                {.layer = Layer::Cliffs, .detail = detail, .area = stencil ? Area::Land : Area::Everywhere},
                {.layer = Layer::Water, .detail = detail, .lit = true},
                {.layer = Layer::Sea, .detail = Detail::Simple, .lit = true},
                {.layer = Layer::Roads, .lit = true, .shift = kHillShift, .opacity = hidden, .depth = Depth::Test,
                 .area = Area::OnLand},
                {.layer = Layer::Highways, .lit = true, .shift = kHillShift, .opacity = hidden, .depth = Depth::Test,
                 .area = Area::OnLand},
                {.layer = Layer::Tracks, .lit = true, .shift = 0.7f, .opacity = thin},
                {.layer = Layer::HighwayEdges, .lit = true, .shift = 0.8f, .opacity = thin},
                {.layer = Layer::Roads, .lit = true, .shift = 1.1f, .opacity = narrow},
                {.layer = Layer::Highways, .lit = true, .shift = 1.4f, .opacity = narrow},
                {.layer = Layer::Stripes, .lit = true, .shift = 2.8f, .opacity = stripes, .depth = Depth::Test},
                {.layer = Layer::Lines, .lit = true, .shift = 3.0f, .opacity = lines, .depth = Depth::Test},
                {.layer = Layer::FarRoads, .detail = Detail::Far, .lit = true, .shift = 1.2f, .opacity = wide},
                {.layer = Layer::FarHighways, .detail = Detail::Far, .lit = true, .shift = 1.5f, .opacity = wide},
                {.layer = Layer::Tunnels, .lit = true, .shift = 1.5f, .opacity = thin, .depth = Depth::Test},
            };
            gTrianglesDrawn = 0;
            gDrawCalls = 0;
            for (const Pass& pass : passes)
            {
                if (pass.opacity > 0.0f)
                {
                    DrawLayer(device, camera, pass, visible[static_cast<std::size_t>(pass.detail)]);
                }
            }
            DrawBars(device, camera);

            gGameStates->Apply();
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

            const render::Rect bar = canvas.Place(render::Anchor::BottomLeft, {32.0f, -32.0f}, {1320.0f, 118.0f});
            painter.FillRoundedRect(bar, 8.0f, kDark.WithAlpha(215));
            const float fps = gFrameSeconds > 0.0f ? 1.0f / gFrameSeconds : 0.0f;
            painter.DrawString({bar.left + 20.0f, bar.top + 18.0f},
                               std::format("Map prototype   {:.0f} FPS   {} thousand triangles   place {:.0f}, {:.0f}   "
                                           "distance {:.0f} m   marks {}",
                                           fps, gTrianglesDrawn / 1000, gCurrent.x, gCurrent.y, gCurrent.distance, gMarks),
                               {fonts::TextMedium(), 22.0f, kWhite, 0.0f});
            painter.DrawString({bar.left + 20.0f, bar.top + 52.0f},
                               std::format("Milliseconds   game {:.1f}   map {:.1f}   showing {:.1f}   video card {:.1f}",
                                           TimeOf(Stage::Game), TimeOf(Stage::Map), TimeOf(Stage::Show),
                                           gGpu.milliseconds),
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
            const float frames = static_cast<float>(gSpeed.frames);
            std::ranges::transform(gSpeed.stages, gStageTimes.begin(),
                                   [frames](float sum) { return sum / frames * 1000.0f; });
            log::Info("Map prototype speed: {:.0f} FPS, a frame {:.1f} ms: game {:.2f}, map {:.2f}, showing {:.2f}; "
                      "video card {:.2f} ms, {} triangles in {} draws at {:.0f} m, tilt {:.0f}",
                      frames / gSpeed.seconds, gSpeed.seconds / frames * 1000.0f, TimeOf(Stage::Game),
                      TimeOf(Stage::Map), TimeOf(Stage::Show), gGpu.milliseconds, gTrianglesDrawn, gDrawCalls,
                      gCurrent.distance, gCurrent.tilt * 180.0f / 3.14159265f);
            gSpeed = {};
            AdaptSmoothness();
        }

        // Follows the target smoothly, at the same pace at any frame rate.
        void MoveCamera(float seconds)
        {
            const float follow = 1.0f - std::exp(-seconds * 9.0f);
            gTarget.tilt = gFlat ? 0.0f : TiltFor(gTarget.distance);
            gCurrent.x = std::lerp(gCurrent.x, gTarget.x, follow);
            gCurrent.y = std::lerp(gCurrent.y, gTarget.y, follow);
            gCurrent.distance = std::exp(std::lerp(std::log(gCurrent.distance), std::log(gTarget.distance), follow));
            gCurrent.turn = std::lerp(gCurrent.turn, gTarget.turn, follow);
            gCurrent.tilt = std::lerp(gCurrent.tilt, gTarget.tilt, follow);
            const float ground = gScene->ground.At(gCurrent.x, gCurrent.y);
            gGround = std::lerp(gGround, ground, follow);

            // The last bit of the way takes forever and moves nothing on the screen: the camera lands early, and the
            // picture can stay as it is. A pixel is about half a thousandth of the distance.
            constexpr float kLanding = 5e-5f;
            const float left = std::max({std::abs(gTarget.x - gCurrent.x), std::abs(gTarget.y - gCurrent.y),
                                         std::abs(gTarget.distance - gCurrent.distance), std::abs(ground - gGround)}) /
                               gCurrent.distance;
            if (std::max({left, std::abs(gTarget.turn - gCurrent.turn), std::abs(gTarget.tilt - gCurrent.tilt)}) < kLanding)
            {
                gCurrent = gTarget;
                gGround = gScene->ground.At(gCurrent.x, gCurrent.y);
            }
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
            MoveCamera(seconds);

            const Camera camera = MakeCamera(gCurrent, gGround, SCREEN_WIDTH / SCREEN_HEIGHT);
            {
                const StageTimer timer(Stage::Map);
                gGpu.Start(device);
                DrawSmoothScene(device, camera);
                gGpu.Stop();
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
            gSpeed = {};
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
            gGround = gScene->ground.At(gCurrent.x, gCurrent.y);
        }

        void Close()
        {
            gVisible = false;
            ReleaseVideoMemory();
            log::Info("Map prototype closed: {:.0f} FPS at {:.0f} m", 1.0f / gFrameSeconds, gCurrent.distance);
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

        // Writes the exact view to the log, so a flaw found in a test can be drawn again from the same side.
        void MarkFlaw()
        {
            ++gMarks;
            log::Info("Map prototype mark {}: place {:.1f} {:.1f}, distance {:.1f}, turn {:.4f}, tilt {:.1f}", gMarks,
                      gCurrent.x, gCurrent.y, gCurrent.distance, gCurrent.turn, gCurrent.tilt * 180.0f / 3.14159265f);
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
                gFlat = !gFlat;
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
        plugin::Events::d3dLostEvent += [] { ReleaseVideoMemory(); };
        plugin::Events::shutdownRwEvent += []
        {
            ReleaseVideoMemory();
            gScene.reset();
        };
    }
}
