#include "core/bake/SceneWriter.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <map>
#include <tuple>
#include <utility>

#include "core/bake/Write.h"

namespace parallax::bake
{
    namespace
    {
        // A picture and all of its smaller levels, down to one pixel.
        void WritePicture(std::ostream& file, Grid<std::uint8_t> picture)
        {
            const auto size = static_cast<std::uint32_t>(picture.Width());
            WriteOne(file, map::PictureHeader{1, size, static_cast<std::uint32_t>(std::bit_width(size))});
            WriteMany(file, picture.Data(), picture.Size());
            while (picture.Width() > 1)
            {
                Grid<std::uint8_t> half(picture.Width() / 2, picture.Height() / 2);
                for (int y = 0; y < half.Height(); ++y)
                {
                    const std::uint8_t* low = picture.Row(2 * y);
                    const std::uint8_t* high = picture.Row(2 * y + 1);
                    std::uint8_t* out = half.Row(y);
                    for (int x = 0; x < half.Width(); ++x)
                    {
                        out[x] = static_cast<std::uint8_t>((low[2 * x] + low[2 * x + 1] + high[2 * x] + high[2 * x + 1] + 2) / 4);
                    }
                }
                picture = std::move(half);
                WriteMany(file, picture.Data(), picture.Size());
            }
        }

        // Corners with the same place, color and place in the pattern become one.
        struct Corner
        {
            map::BarVertex vertex;

            friend bool operator<(const Corner& a, const Corner& b)
            {
                const auto key = [](const map::BarVertex& v) { return std::tie(v.x, v.y, v.z, v.color, v.u, v.v); };
                return key(a.vertex) < key(b.vertex);
            }
        };

        void WriteBarTile(std::ostream& file, const std::vector<const BarSheet*>& sheets)
        {
            constexpr std::size_t kMost = 0xFFFF / 3; // sheets in one part, so 16-bit indices are enough
            constexpr float kFar = 1e9f;
            map::BarHeader header{{kFar, kFar, kFar}, {-kFar, -kFar, -kFar}, 0, 0, 0};
            std::vector<map::BarPart> parts;
            std::vector<map::BarVertex> vertices;
            std::vector<std::uint16_t> indices;
            for (std::size_t first = 0; first < sheets.size();)
            {
                std::map<Corner, std::uint16_t> numbers;
                map::BarPart part{sheets[first]->pattern, static_cast<std::uint32_t>(vertices.size()), 0,
                                  static_cast<std::uint32_t>(indices.size()), 0};
                std::size_t end = first;
                for (; end < sheets.size() && end < first + kMost && sheets[end]->pattern == part.pattern; ++end)
                {
                    const BarSheet& sheet = *sheets[end];
                    for (std::size_t i = 0; i < 3; ++i)
                    {
                        const Vec3& at = sheet.corners[i];
                        const Corner corner{{at.x, at.y, at.z, sheet.colors[i], sheet.places[i].u, sheet.places[i].v}};
                        const auto [entry, isNew] = numbers.emplace(corner, static_cast<std::uint16_t>(numbers.size()));
                        if (isNew)
                        {
                            vertices.push_back(corner.vertex);
                            const float place[3] = {at.x, at.y, at.z};
                            for (int axis = 0; axis < 3; ++axis)
                            {
                                header.low[axis] = std::min(header.low[axis], place[axis]);
                                header.high[axis] = std::max(header.high[axis], place[axis]);
                            }
                        }
                        indices.push_back(entry->second);
                    }
                }
                part.vertexCount = static_cast<std::uint32_t>(vertices.size()) - part.firstVertex;
                part.indexCount = static_cast<std::uint32_t>(indices.size()) - part.firstIndex;
                parts.push_back(part);
                first = end;
            }
            header.vertexCount = static_cast<std::uint32_t>(vertices.size());
            header.indexCount = static_cast<std::uint32_t>(indices.size());
            header.partCount = static_cast<std::uint32_t>(parts.size());
            WriteOne(file, header);
            WriteMany(file, parts);
            WriteMany(file, vertices);
            WriteMany(file, indices);
        }

        void WriteBars(std::ostream& file, const Bars& bars)
        {
            WriteOne(file, static_cast<std::uint32_t>(bars.patterns.size()));
            for (const Grid<std::uint8_t>& pattern : bars.patterns)
            {
                WritePicture(file, pattern);
            }

            constexpr float kTile = 768.0f;     // meters
            constexpr float kStart = -12288.0f; // far outside of the map
            std::map<std::pair<int, int>, std::vector<const BarSheet*>> tiles;
            for (const BarSheet& sheet : bars.sheets)
            {
                const Vec3 middle = (sheet.corners[0] + sheet.corners[1] + sheet.corners[2]) * (1.0f / 3.0f);
                const auto tile = [](float value) { return static_cast<int>(std::floor((value - kStart) / kTile)); };
                tiles[{tile(middle.y), tile(middle.x)}].push_back(&sheet);
            }
            WriteOne(file, static_cast<std::uint32_t>(tiles.size()));
            for (auto& [place, sheets] : tiles)
            {
                std::ranges::stable_sort(sheets, {}, [](const BarSheet* sheet) { return sheet->pattern; });
                WriteBarTile(file, sheets);
            }
        }

        void WriteName(std::ostream& file, const char (&name)[5])
        {
            file.write(name, 4);
        }

        void WriteSurface(std::ostream& file, const Grid<float>& surface, float cell)
        {
            WriteName(file, "SURF");
            WriteOne(file, map::GridHeader{static_cast<std::uint32_t>(surface.Width()), cell});
            std::vector<std::int16_t> stored(surface.Size());
            std::transform(surface.Data(), surface.Data() + surface.Size(), stored.begin(),
                           [](float height) { return static_cast<std::int16_t>(std::lround(height / map::kSurfaceStep)); });
            WriteMany(file, stored);
        }

        void WriteRoads(std::ostream& file, const RoadGraph& graph)
        {
            WriteName(file, "ROAD");
            WriteOne(file, map::RoadsHeader{static_cast<std::uint32_t>(graph.junctions.size()),
                                            static_cast<std::uint32_t>(graph.roads.size()),
                                            static_cast<std::uint32_t>(graph.points.size())});
            WriteMany(file, graph.junctions);
            WriteMany(file, graph.roads);
            WriteMany(file, graph.points);
        }
    }

    void WriteScene(std::ostream& file, const SceneBuilder& tiles, const SceneExtras& extras)
    {
        map::FileHeader header{{}, map::kSceneVersion, tiles.TileCount(), extras.waterColor,
                               static_cast<std::uint32_t>(extras.ground.Width()), extras.gridCell, extras.source};
        std::ranges::copy(map::kSceneMagic, header.magic);
        WriteOne(file, header);
        WriteMany(file, extras.ground.Data(), extras.ground.Size());
        WriteMany(file, extras.obstacles.Data(), extras.obstacles.Size());
        WritePicture(file, extras.light);
        tiles.WriteTiles(file);
        WriteBars(file, extras.bars);
        WriteSurface(file, extras.surface, extras.surfaceCell);
        WriteRoads(file, extras.roads);
    }
}
