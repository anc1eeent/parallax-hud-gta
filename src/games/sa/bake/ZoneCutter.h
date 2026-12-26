// Cuts the triangles of the land along the borders of the zones, so every triangle has one color and the borders are
// smooth lines.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "core/bake/Simplify.h"
#include "games/sa/bake/Zones.h"

namespace parallax::sa::baker
{
    using bake::Shape;

    // The zone of a triangle, or this for what lies under water.
    inline constexpr std::uint8_t kUnderWater = static_cast<std::uint8_t>(Zone::Count);

    struct ZonedTriangles
    {
        std::vector<Shape> shapes;
        std::vector<std::uint8_t> zones; // a Zone or kUnderWater for each shape
    };

    // How closely the triangles follow the borders. All lengths are in meters.
    struct CutPrecision
    {
        float longest;       // of all edges, so no piece reaches far
        float longestInTown; // of the edges at a border
        float longestInWild;
        float shortest; // a shorter edge is never cut, even if several borders cross it
        float error;    // how far a border may be from its real place
    };

    class ZoneCutter
    {
    public:
        // How far the pictures have to reach beyond the core, in meters: as far as a piece can, and half of that again to
        // see the borders there.
        static constexpr int MarginFor(float longest)
        {
            return 2 * (static_cast<int>(longest * 1.5f) / 2 + 2);
        }

        // `land` is above 127 where there is land, and `town` tells how much of a town a place is. All pictures cover the
        // same window and have the same pixels. The core is given in meters. Without `town` everything is wild.
        ZoneCutter(ZoneFields fields, Grid<std::uint8_t> land, const Grid<float>& town, const CutPrecision& precision,
                   const Window& core);

        // Adds the pieces of a triangle that touch the core. Neighboring triangles get the same corners on their common
        // edge, even if they are cut by a cutter for another part of the map.
        void Cut(const Shape& triangle, ZonedTriangles& result) const;

        // The strongest zone at a place, whether it is land or not.
        std::uint8_t ZoneAt(const Vec3& place) const;

    private:
        // Between which pixels a place lies, and how close it is to them.
        struct Spot
        {
            std::size_t pixel; // the south-western one of the four
            float right;
            float up;
        };

        Spot SpotOf(const Vec3& place) const;
        float Sample(const Grid<std::uint8_t>& picture, const Spot& spot) const;
        std::uint8_t ZoneAt(const Spot& spot) const;
        std::uint8_t LabelAt(const Vec3& place) const;

        // How much more a place belongs to one label than to another.
        float Difference(const Vec3& place, std::uint8_t label, std::uint8_t other) const;

        bool TouchesCore(const Shape& triangle) const;
        bool MustSplit(const Vec3& a, const Vec3& b) const;
        bool HasSeveralBorders(const Vec3& a, const Vec3& b, float length) const;
        void CutFurther(const Shape& triangle, int depth, ZonedTriangles& result) const;

        // What happens to a triangle whose edges are crossed by one border at most.
        void CutSmall(const Shape& triangle, ZonedTriangles& result) const;
        void CutOffCorner(const Shape& triangle, std::uint8_t label, std::uint8_t other, ZonedTriangles& result) const;
        void CutAroundPoint(const Shape& triangle, const std::array<std::uint8_t, 3>& labels, ZonedTriangles& result) const;

        // The place on an edge where the border crosses it.
        Vec3 Crossing(const Vec3& a, std::uint8_t labelA, const Vec3& b, std::uint8_t labelB) const;

        // Adds the places between two points of a border where it is not straight.
        void Follow(const Vec3& from, const Vec3& to, std::uint8_t label, std::uint8_t other, int depth,
                    std::vector<Vec3>& points) const;

        ZoneFields fields_;
        CutPrecision precision_;
        float cell_; // meters
        Vec3 low_;   // the corners of the core
        Vec3 high_;
        Grid<std::uint8_t> land_;
        Grid<std::uint8_t> labels_;  // the zones, or kUnderWater
        Grid<std::uint8_t> longest_; // edges at a border, in 0.2 m
        Grid<float> toBorder_;       // pixels
    };
}
