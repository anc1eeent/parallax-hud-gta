// Meshes, and how to draw them with fewer triangles.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <utility>
#include <vector>

#include "core/Vec3.h"

namespace parallax::bake
{
    using Shape = std::array<Vec3, 3>; // a triangle

    // Triangles that share their corners.
    struct Mesh
    {
        std::vector<Vec3> corners;
        std::vector<std::uint32_t> indices; // three for each triangle

        std::size_t TriangleCount() const
        {
            return indices.size() / 3;
        }

        Shape At(std::size_t triangle) const
        {
            return {corners[indices[3 * triangle]], corners[indices[3 * triangle + 1]], corners[indices[3 * triangle + 2]]};
        }
    };

    // A place, rounded to 1/64 of a meter, as one number.
    std::uint64_t PlaceKey(const Vec3& place);

    // Makes a mesh from triangles: corners that lie in the same place, within 1/64 of a meter, become one. Triangles that
    // become lines disappear.
    class Welder
    {
    public:
        // Corners are only joined between triangles of the same kind, 0 to 15.
        void Add(const Shape& triangle, std::uint8_t kind = 0);

        const std::vector<std::uint8_t>& Kinds() const // of each corner
        {
            return kinds_;
        }

        Mesh Take()
        {
            return std::move(mesh_);
        }

    private:
        std::uint32_t CornerAt(const Vec3& place, std::uint8_t kind);
        void MakeRoom();

        Mesh mesh_;
        std::vector<std::uint8_t> kinds_;
        std::vector<std::uint64_t> keys_; // of each corner
        // A corner is at the place that its key points to, or shortly after it. At least half of the table is empty.
        std::vector<std::uint32_t> table_;
    };

    Mesh Weld(std::span<const Shape> triangles);

    // Takes out the corners that no triangle uses. `kinds` has a number for each corner.
    void DropUnusedCorners(Mesh& mesh, std::vector<std::uint8_t>& kinds);

    // Takes away as many triangles as possible while the shape changes by at most `error` meters. Parts smaller than that
    // disappear. The corners stay, and only fewer of them are used. Those with a 1 in `locked` keep their place.
    void Simplify(Mesh& mesh, float error, std::span<const std::uint8_t> locked = {});
}
