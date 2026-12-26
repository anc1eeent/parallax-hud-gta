#include "core/bake/Simplify.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

#include "meshoptimizer/meshoptimizer.h"

namespace parallax::bake
{
    namespace
    {
        constexpr std::uint32_t kEmpty = ~0u;

        // Spreads neighboring keys over the whole table.
        std::size_t Scatter(std::uint64_t key)
        {
            return static_cast<std::size_t>((key * 0x9E3779B97F4A7C15ull) >> 32);
        }
    }

    std::uint64_t PlaceKey(const Vec3& place)
    {
        // 20 bits hold the whole map at this precision, and four are left for the kind of a corner.
        constexpr float kPerMeter = 64.0f;
        constexpr long kMiddle = 1 << 19;
        const auto round = [](float value) { return static_cast<std::uint64_t>(std::lround(value * kPerMeter) + kMiddle); };
        return (round(place.x) << 44) | (round(place.y) << 24) | (round(place.z) << 4);
    }

    void Welder::MakeRoom()
    {
        constexpr std::size_t kSmallest = 1024;
        table_.assign(std::max(kSmallest, table_.size() * 2), kEmpty);
        const std::size_t mask = table_.size() - 1;
        for (std::uint32_t i = 0; i < keys_.size(); ++i)
        {
            std::size_t place = Scatter(keys_[i]) & mask;
            while (table_[place] != kEmpty)
            {
                place = (place + 1) & mask;
            }
            table_[place] = i;
        }
    }

    std::uint32_t Welder::CornerAt(const Vec3& corner, std::uint8_t kind)
    {
        if (keys_.size() * 2 >= table_.size())
        {
            MakeRoom();
        }
        const std::uint64_t key = PlaceKey(corner) | kind;
        const std::size_t mask = table_.size() - 1;
        std::size_t place = Scatter(key) & mask;
        while (table_[place] != kEmpty)
        {
            if (keys_[table_[place]] == key)
            {
                return table_[place];
            }
            place = (place + 1) & mask;
        }
        const auto number = static_cast<std::uint32_t>(keys_.size());
        table_[place] = number;
        keys_.push_back(key);
        kinds_.push_back(kind);
        mesh_.corners.push_back(corner);
        return number;
    }

    void Welder::Add(const Shape& triangle, std::uint8_t kind)
    {
        const std::uint32_t a = CornerAt(triangle[0], kind);
        const std::uint32_t b = CornerAt(triangle[1], kind);
        const std::uint32_t c = CornerAt(triangle[2], kind);
        if (a != b && b != c && a != c)
        {
            mesh_.indices.insert(mesh_.indices.end(), {a, b, c});
        }
    }

    Mesh Weld(std::span<const Shape> triangles)
    {
        Welder welder;
        for (const Shape& triangle : triangles)
        {
            welder.Add(triangle);
        }
        return welder.Take();
    }

    void Simplify(Mesh& mesh, float error, std::span<const std::uint8_t> locked)
    {
        if (mesh.TriangleCount() < 2)
        {
            return;
        }
        // Near the middle of the coordinates numbers are more precise.
        Vec3 low = mesh.corners[0];
        Vec3 high = mesh.corners[0];
        for (const Vec3& corner : mesh.corners)
        {
            low = {std::min(low.x, corner.x), std::min(low.y, corner.y), std::min(low.z, corner.z)};
            high = {std::max(high.x, corner.x), std::max(high.y, corner.y), std::max(high.z, corner.z)};
        }
        const Vec3 middle = (low + high) * 0.5f;
        std::vector<Vec3> corners(mesh.corners.size());
        std::ranges::transform(mesh.corners, corners.begin(), [&](const Vec3& corner) { return corner - middle; });

        constexpr unsigned int kOptions = meshopt_SimplifyErrorAbsolute | meshopt_SimplifyPrune;
        std::vector<std::uint32_t> indices(mesh.indices.size());
        const std::size_t count = meshopt_simplifyWithAttributes(
            indices.data(), mesh.indices.data(), mesh.indices.size(), &corners[0].x, corners.size(), sizeof(Vec3), nullptr, 0,
            nullptr, 0, locked.empty() ? nullptr : locked.data(), 0, error, kOptions, nullptr);
        indices.resize(count);
        mesh.indices = std::move(indices);
    }

    void DropUnusedCorners(Mesh& mesh, std::vector<std::uint8_t>& kinds)
    {
        std::vector<std::uint32_t> numbers(mesh.corners.size(), kEmpty);
        std::vector<Vec3> corners;
        std::vector<std::uint8_t> kept;
        for (std::uint32_t& index : mesh.indices)
        {
            if (numbers[index] == kEmpty)
            {
                numbers[index] = static_cast<std::uint32_t>(corners.size());
                corners.push_back(mesh.corners[index]);
                kept.push_back(kinds[index]);
            }
            index = numbers[index];
        }
        corners.shrink_to_fit();
        mesh.indices.shrink_to_fit();
        mesh.corners = std::move(corners);
        kinds = std::move(kept);
    }
}
