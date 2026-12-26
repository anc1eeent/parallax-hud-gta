// Flat shapes with straight edges and holes, as seen from above: the areas of roads.
//
// Coordinates are whole millimeters, so joining and cutting shapes never leaves gaps between them.

#pragma once

#include <span>
#include <vector>

#include "clipper2/clipper.core.h"
#include "core/Vec3.h"

namespace parallax::bake
{
    struct Rectangle
    {
        float left;
        float bottom;
        float right;
        float top;
    };

    // How the ends of a line are shaped when it becomes an area.
    enum class LineEnd
    {
        Straight,
        Round,
    };

    enum class Corner
    {
        Round,
        Sharp,
    };

    class Area
    {
    public:
        Area() = default;

        // From corners around it, in any direction.
        static Area FromCorners(std::span<const Vec3> corners);
        static Area FromRectangles(std::span<const Rectangle> rectangles);

        // A line that got a width.
        static Area FromLine(std::span<const Vec3> points, float halfWidth, LineEnd end);

        static Area Join(std::span<const Area> areas);

        Area Joined(const Area& other) const;
        Area Without(const Area& other) const;
        Area Common(const Area& other) const;

        // Makes the area wider on all sides, or narrower if `meters` is negative.
        Area Grown(float meters, Corner corner = Corner::Round) const;

        // Takes away corners that change the outline by less than this.
        Area Simplified(float meters) const;

        // Leaves out pieces that are smaller than this and fills the holes that are smaller than that. Square meters.
        Area WithoutSmall(float smallestPiece, float smallestHole) const;

        // Fills the holes for which fill(hole) is true; `hole` is an area of its own.
        template <typename Fill>
        Area WithFilledHoles(Fill&& fill) const
        {
            Area result;
            for (const Clipper2Lib::Path64& path : paths_)
            {
                if (IsHole(path))
                {
                    Area hole;
                    hole.paths_.push_back(Reversed(path));
                    if (fill(static_cast<const Area&>(hole)))
                    {
                        continue;
                    }
                }
                result.paths_.push_back(path);
            }
            return result;
        }

        // The pieces that don't touch each other, each with its holes.
        std::vector<Area> Pieces() const;

        // The part inside of a rectangle.
        Area Clipped(const Rectangle& rectangle) const;

        bool IsEmpty() const
        {
            return paths_.empty();
        }

        double SquareMeters() const;
        double EdgeLength() const; // of its outer edges, in meters
        Rectangle Bounds() const;
        bool Contains(float x, float y) const;
        Vec3 PlaceInside() const; // some place that belongs to a piece

        // Triangles that cover the area. Three corners for each; the heights are 0. Every corner of the outline is a
        // corner of some triangle.
        std::vector<Vec3> Triangles() const;

        // Its edges: outlines are counterclockwise, holes clockwise. In millimeters.
        const Clipper2Lib::Paths64& Paths() const
        {
            return paths_;
        }

        Clipper2Lib::Paths64& Paths()
        {
            return paths_;
        }

    private:
        static bool IsHole(const Clipper2Lib::Path64& path);
        static Clipper2Lib::Path64 Reversed(Clipper2Lib::Path64 path);

        Clipper2Lib::Paths64 paths_;
    };
}
