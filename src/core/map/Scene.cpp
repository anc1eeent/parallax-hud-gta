#include "core/map/Scene.h"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <fstream>
#include <ios>
#include <utility>

#include "core/Log.h"

namespace parallax::map
{
    namespace
    {
        using Clock = std::chrono::steady_clock;

        // The version of the file format. A file with another one has to be made again.
        constexpr std::uint32_t kVersion = 4;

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
                log::Error("Map: no memory for a picture of {}x{}", size, size);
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
                log::Error("Map: no memory for vertices");
                return false;
            }
            file.read(static_cast<char*>(memory), vertexBytes);
            vertices->Unlock();
            const UINT indexBytes = indexCount * sizeof(std::uint16_t);
            if (FAILED(device->CreateIndexBuffer(indexBytes, D3DUSAGE_WRITEONLY, D3DFMT_INDEX16, D3DPOOL_MANAGED,
                                                 &indices, nullptr)) ||
                FAILED(indices->Lock(0, 0, &memory, 0)))
            {
                log::Error("Map: no memory for triangles");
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
                log::Error("Map: the scene file is damaged");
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

        // The parts after the end of the older scene files. A file without them still makes a map.
        struct GridHeader
        {
            std::uint32_t side; // cells
            float cell;         // meters
        };

        struct RoadsHeader
        {
            std::uint32_t junctionCount;
            std::uint32_t roadCount;
            std::uint32_t pointCount;
        };

        HeightGrid LoadSurface(std::ifstream& file)
        {
            constexpr std::uint32_t kMostCells = 4096;
            constexpr float kStep = 1.0f / 32.0f; // meters for one unit of a stored height
            GridHeader header{};
            if (!file.read(reinterpret_cast<char*>(&header), sizeof(header)) || header.side < 2 || header.side > kMostCells)
            {
                return {};
            }
            std::vector<std::int16_t> stored(static_cast<std::size_t>(header.side) * header.side);
            file.read(reinterpret_cast<char*>(stored.data()),
                      static_cast<std::streamsize>(stored.size() * sizeof(std::int16_t)));
            HeightGrid grid{static_cast<int>(header.side), header.cell, {}};
            grid.values.resize(stored.size());
            std::ranges::transform(stored, grid.values.begin(), [](std::int16_t height) { return height * kStep; });
            return grid;
        }

        Roads LoadRoads(std::ifstream& file)
        {
            constexpr std::uint32_t kMost = 1u << 20;
            RoadsHeader header{};
            if (!file.read(reinterpret_cast<char*>(&header), sizeof(header)) || header.junctionCount > kMost ||
                header.roadCount > kMost || header.pointCount > kMost)
            {
                return {};
            }
            const auto read = [&file]<typename T>(std::vector<T>& values, std::uint32_t count)
            {
                values.resize(count);
                file.read(reinterpret_cast<char*>(values.data()), static_cast<std::streamsize>(count * sizeof(T)));
            };
            std::vector<Vector> junctions;
            std::vector<Road> roads;
            std::vector<Vector> points;
            read(junctions, header.junctionCount);
            read(roads, header.roadCount);
            read(points, header.pointCount);
            return file ? Roads(std::move(junctions), std::move(roads), std::move(points)) : Roads();
        }

        void LoadMore(std::ifstream& file, Scene& scene)
        {
            char name[4];
            while (file.read(name, sizeof(name)))
            {
                if (std::memcmp(name, "SURF", sizeof(name)) == 0)
                {
                    scene.heights.surface = LoadSurface(file);
                }
                else if (std::memcmp(name, "ROAD", sizeof(name)) == 0)
                {
                    scene.roads = LoadRoads(file);
                }
                else
                {
                    break; // from a newer version of the mod
                }
            }
            if (scene.heights.surface.values.empty())
            {
                scene.heights.surface = scene.heights.ground;
            }
            if (scene.roads.Empty())
            {
                log::Warning("Map: the scene file has no roads for the route, so it goes straight");
            }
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
                    log::Error("Map: the scene file is damaged");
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
    }

    std::optional<Scene> LoadScene(IDirect3DDevice9* device, const std::filesystem::path& path)
    {
        const Clock::time_point start = Clock::now();
        std::ifstream file(path, std::ios::binary);
        FileHeader header{};
        if (!file.read(reinterpret_cast<char*>(&header), sizeof(header)) ||
            std::memcmp(header.magic, "PMAP", 4) != 0)
        {
            log::Error("Map: can't read {}", path.string());
            return std::nullopt;
        }
        if (header.version != kVersion)
        {
            log::Error("Map: the scene file has version {}, version {} is needed", header.version, kVersion);
            return std::nullopt;
        }

        Scene scene;
        scene.waterColor = header.waterColor;
        scene.heights.ground = LoadGrid(file, header);
        scene.heights.obstacles = LoadGrid(file, header);
        scene.light = LoadPicture(device, file, D3DFMT_L8);
        if (!scene.light)
        {
            log::Error("Map: the light of the map couldn't be loaded");
            return std::nullopt;
        }
        scene.tiles.reserve(header.tileCount);
        for (std::uint32_t i = 0; i < header.tileCount; ++i)
        {
            std::optional<Tile> tile = LoadTile(device, file);
            if (!tile)
            {
                return std::nullopt;
            }
            scene.tiles.push_back(std::move(*tile));
        }
        // The map is complete without them, so a video card that can't show them is no reason to give up.
        if (!LoadBars(device, file, scene))
        {
            log::Warning("Map: bridges and masts stay without their bars");
            scene.bars.clear();
        }
        if (!file)
        {
            log::Error("Map: the scene file ends early");
            return std::nullopt;
        }

        LoadMore(file, scene);

        file.clear(); // it has been read until its end
        const double megabytes = static_cast<double>(file.tellg()) / (1024.0 * 1024.0);
        log::Info("Map: {} tiles, {:.1f} MB, loaded in {} ms", header.tileCount, megabytes,
                  std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - start).count());
        return scene;
    }
}
