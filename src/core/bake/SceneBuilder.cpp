#include "core/bake/SceneBuilder.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <limits>
#include <utility>

#include "core/bake/Write.h"
#include "meshoptimizer/meshoptimizer.h"

namespace parallax::bake
{
    namespace
    {
        // The sides of the tiles, in meters. The farther the camera, the more of the map it shows at once.
        constexpr float kTileSides[map::kDetailCount] = {384.0f, 1024.0f, 2048.0f};

        // Tiles are counted from here, far outside of the map, so their numbers are never negative.
        constexpr float kStart = -12288.0f;
    }

    void SceneBuilder::Add(map::Detail detail, map::Layer layer, std::span<const ColoredShape> triangles)
    {
        const float side = kTileSides[static_cast<std::size_t>(detail)];
        std::vector<ColoredShape>* last = nullptr;
        TileKey lastTile{};
        for (const ColoredShape& triangle : triangles)
        {
            const auto& [a, b, c] = triangle.corners;
            const auto tile = [side](float p, float q, float r)
            {
                const float middle = (std::min({p, q, r}) + std::max({p, q, r})) / 2.0f;
                return static_cast<int>(std::floor((middle - kStart) / side));
            };
            const TileKey key{detail, tile(a.y, b.y, c.y), tile(a.x, b.x, c.x)};
            if (last == nullptr || key != lastTile)
            {
                last = &waiting_[{key, layer}];
                lastTile = key;
            }
            last->push_back(triangle);
        }
    }

    void SceneBuilder::Pack(const Workers& workers)
    {
        std::vector<std::pair<const PieceKey, std::vector<ColoredShape>>*> work;
        for (auto& entry : waiting_)
        {
            work.push_back(&entry);
        }
        std::vector<std::vector<Piece>> done(work.size());
        workers.ForEach(work.size(), [&](std::size_t i)
        {
            done[i] = PackPiece(work[i]->first.layer, work[i]->second);
            work[i]->second = std::vector<ColoredShape>(); // {} would keep the memory
        });
        for (std::size_t i = 0; i < work.size(); ++i)
        {
            std::vector<Piece>& pieces = tiles_[work[i]->first.tile];
            std::ranges::move(done[i], std::back_inserter(pieces));
        }
        waiting_.clear();
    }

    std::vector<SceneBuilder::Piece> SceneBuilder::PackPiece(map::Layer layer, std::span<const ColoredShape> triangles)
    {
        // Few enough corners for 16-bit indices, whatever the triangles share.
        constexpr std::size_t kMost = std::numeric_limits<std::uint16_t>::max() / 3;
        constexpr std::uint32_t kEmpty = ~0u;
        std::vector<Piece> pieces;
        for (std::size_t first = 0; first < triangles.size(); first += kMost)
        {
            const std::span<const ColoredShape> chunk = triangles.subspan(first, std::min(kMost, triangles.size() - first));

            // Corners in the same place with the same color become one.
            struct Key
            {
                int x, y, z;
                std::uint32_t color;

                bool operator==(const Key&) const = default;
            };
            std::vector<Key> keys;
            std::vector<map::Vertex> vertices;
            std::vector<std::uint32_t> indices;
            indices.reserve(chunk.size() * 3);
            std::vector<std::uint32_t> table(std::bit_ceil(chunk.size() * 6 + 1), kEmpty);
            const std::size_t mask = table.size() - 1;
            for (const ColoredShape& triangle : chunk)
            {
                std::array<std::uint32_t, 3> corners{};
                for (std::size_t i = 0; i < 3; ++i)
                {
                    const Vec3& at = triangle.corners[i];
                    const auto round = [](float value) { return static_cast<int>(std::lround(value * 64.0f)); };
                    const Key key{round(at.x), round(at.y), round(at.z), triangle.colors[i]};
                    const std::uint32_t hash = (static_cast<std::uint32_t>(key.x) * 73856093u) ^
                                               (static_cast<std::uint32_t>(key.y) * 19349663u) ^
                                               (static_cast<std::uint32_t>(key.z) * 83492791u) ^ (key.color * 2654435761u);
                    std::size_t place = (hash ^ (hash >> 15)) & mask;
                    while (table[place] != kEmpty && keys[table[place]] != key)
                    {
                        place = (place + 1) & mask;
                    }
                    if (table[place] == kEmpty)
                    {
                        table[place] = static_cast<std::uint32_t>(vertices.size());
                        keys.push_back(key);
                        vertices.push_back({at.x, at.y, at.z, triangle.colors[i]});
                    }
                    corners[i] = table[place];
                }
                if (corners[0] != corners[1] && corners[1] != corners[2] && corners[0] != corners[2])
                {
                    indices.insert(indices.end(), corners.begin(), corners.end());
                }
            }
            if (indices.empty())
            {
                continue;
            }

            // First the order in which the video card computes the fewest corners, then the corners in the order of use.
            Piece piece{.layer = layer, .vertices = {}, .indices = {}};
            std::vector<std::uint32_t> ordered(indices.size());
            meshopt_optimizeVertexCache(ordered.data(), indices.data(), indices.size(), vertices.size());
            piece.vertices.resize(vertices.size());
            const std::size_t used = meshopt_optimizeVertexFetch(piece.vertices.data(), ordered.data(), ordered.size(),
                                                                 vertices.data(), vertices.size(), sizeof(map::Vertex));
            piece.vertices.resize(used);
            piece.vertices.shrink_to_fit();
            piece.indices.assign(ordered.begin(), ordered.end());
            pieces.push_back(std::move(piece));
        }
        return pieces;
    }

    void SceneBuilder::WriteTiles(std::ostream& file) const
    {
        for (const auto& [key, pieces] : tiles_)
        {
            std::vector<const Piece*> sorted;
            for (const Piece& piece : pieces)
            {
                sorted.push_back(&piece);
            }
            std::ranges::stable_sort(sorted, {}, [](const Piece* piece) { return piece->layer; });

            constexpr float kFar = 1e9f;
            map::TileHeader header{key.detail, {kFar, kFar, kFar}, {-kFar, -kFar, -kFar}, 0, 0,
                                   static_cast<std::uint32_t>(sorted.size())};
            std::vector<map::Part> parts;
            for (const Piece* piece : sorted)
            {
                const auto vertexCount = static_cast<std::uint32_t>(piece->vertices.size());
                const auto indexCount = static_cast<std::uint32_t>(piece->indices.size());
                parts.push_back({piece->layer, header.vertexCount, vertexCount, header.indexCount, indexCount});
                header.vertexCount += vertexCount;
                header.indexCount += indexCount;
                for (const map::Vertex& vertex : piece->vertices)
                {
                    const float place[3] = {vertex.x, vertex.y, vertex.z};
                    for (int i = 0; i < 3; ++i)
                    {
                        header.low[i] = std::min(header.low[i], place[i]);
                        header.high[i] = std::max(header.high[i], place[i]);
                    }
                }
            }
            WriteOne(file, header);
            WriteMany(file, parts);
            for (const Piece* piece : sorted)
            {
                WriteMany(file, piece->vertices);
            }
            for (const Piece* piece : sorted)
            {
                WriteMany(file, piece->indices);
            }
        }
    }

    std::array<std::array<std::size_t, map::kLayerCount>, map::kDetailCount> SceneBuilder::CountTriangles() const
    {
        std::array<std::array<std::size_t, map::kLayerCount>, map::kDetailCount> count{};
        for (const auto& [key, pieces] : tiles_)
        {
            for (const Piece& piece : pieces)
            {
                count[static_cast<std::size_t>(key.detail)][static_cast<std::size_t>(piece.layer)] += piece.indices.size() / 3;
            }
        }
        return count;
    }
}
