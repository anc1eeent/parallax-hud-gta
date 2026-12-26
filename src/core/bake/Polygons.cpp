#include "core/bake/Polygons.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <functional>
#include <utility>

#include "clipper2/clipper.h"
#include "clipper2/clipper.offset.h"
#include "clipper2/clipper.triangulation.h"

namespace parallax::bake
{
    namespace
    {
        namespace c2 = Clipper2Lib;

        constexpr double kPerMeter = 1000.0;
        constexpr float kMeter = 0.001f;
        constexpr double kSquareMeters = 1.0 / (kPerMeter * kPerMeter);

        c2::Point64 ToPoint(float x, float y)
        {
            return {std::llround(static_cast<double>(x) * kPerMeter), std::llround(static_cast<double>(y) * kPerMeter)};
        }

        c2::Rect64 ToRect(const Rectangle& rectangle)
        {
            const c2::Point64 low = ToPoint(rectangle.left, rectangle.bottom);
            const c2::Point64 high = ToPoint(rectangle.right, rectangle.top);
            return {low.x, low.y, high.x, high.y};
        }

        c2::Paths64 Combine(c2::ClipType type, const c2::Paths64& a, const c2::Paths64& b)
        {
            c2::Paths64 result;
            c2::Clipper64 clipper;
            clipper.AddSubject(a);
            clipper.AddClip(b);
            clipper.Execute(type, c2::FillRule::NonZero, result);
            return result;
        }

        // Round corners get about this many edges for a quarter of a circle.
        constexpr double kEdgesPerQuarter = 5.0;

        double ArcTolerance(double radius)
        {
            return std::max(1.0, std::fabs(radius) * (1.0 - std::cos(3.14159265 / 4.0 / kEdgesPerQuarter)));
        }
    }

    bool Area::IsHole(const c2::Path64& path)
    {
        return c2::Area(path) < 0.0;
    }

    c2::Path64 Area::Reversed(c2::Path64 path)
    {
        std::ranges::reverse(path);
        return path;
    }

    Area Area::FromCorners(std::span<const Vec3> corners)
    {
        c2::Path64 path;
        for (const Vec3& corner : corners)
        {
            path.push_back(ToPoint(corner.x, corner.y));
        }
        Area area;
        area.paths_.push_back(IsHole(path) ? Reversed(std::move(path)) : std::move(path));
        return area;
    }

    Area Area::FromRectangles(std::span<const Rectangle> rectangles)
    {
        c2::Paths64 paths;
        for (const Rectangle& rectangle : rectangles)
        {
            const c2::Rect64 rect = ToRect(rectangle);
            paths.push_back({{rect.left, rect.top}, {rect.right, rect.top}, {rect.right, rect.bottom}, {rect.left, rect.bottom}});
        }
        Area area;
        area.paths_ = Combine(c2::ClipType::Union, paths, {});
        return area;
    }

    Area Area::FromLine(std::span<const Vec3> points, float halfWidth, LineEnd end)
    {
        c2::Path64 path;
        for (const Vec3& point : points)
        {
            path.push_back(ToPoint(point.x, point.y));
        }
        const double radius = halfWidth * kPerMeter;
        c2::ClipperOffset offset(2.0, ArcTolerance(radius));
        offset.AddPath(path, c2::JoinType::Round, end == LineEnd::Round ? c2::EndType::Round : c2::EndType::Butt);
        Area area;
        offset.Execute(radius, area.paths_);
        return area;
    }

    Area Area::Join(std::span<const Area> areas)
    {
        c2::Paths64 paths;
        for (const Area& area : areas)
        {
            paths.insert(paths.end(), area.paths_.begin(), area.paths_.end());
        }
        Area result;
        result.paths_ = Combine(c2::ClipType::Union, paths, {});
        return result;
    }

    Area Area::Joined(const Area& other) const
    {
        Area result;
        result.paths_ = Combine(c2::ClipType::Union, paths_, other.paths_);
        return result;
    }

    Area Area::Without(const Area& other) const
    {
        if (other.IsEmpty())
        {
            return *this;
        }
        Area result;
        result.paths_ = Combine(c2::ClipType::Difference, paths_, other.paths_);
        return result;
    }

    Area Area::Common(const Area& other) const
    {
        Area result;
        result.paths_ = Combine(c2::ClipType::Intersection, paths_, other.paths_);
        return result;
    }

    Area Area::Grown(float meters, Corner corner) const
    {
        const double distance = meters * kPerMeter;
        c2::ClipperOffset offset(2.0, ArcTolerance(distance));
        offset.AddPaths(paths_, corner == Corner::Round ? c2::JoinType::Round : c2::JoinType::Miter, c2::EndType::Polygon);
        Area result;
        offset.Execute(distance, result.paths_);
        return result;
    }

    Area Area::Simplified(float meters) const
    {
        // Simpler outlines can cross each other, and joining them puts that right.
        Area result;
        result.paths_ = Combine(c2::ClipType::Union, c2::SimplifyPaths(paths_, meters * kPerMeter, true), {});
        return result;
    }

    Area Area::WithoutSmall(float smallestPiece, float smallestHole) const
    {
        Area result;
        for (const c2::Path64& path : paths_)
        {
            const double area = c2::Area(path) * kSquareMeters;
            if (area >= smallestPiece || area < -smallestHole)
            {
                result.paths_.push_back(path);
            }
        }
        // A piece may have gone while its hole was too large to go.
        result.paths_ = Combine(c2::ClipType::Union, result.paths_, {});
        std::erase_if(result.paths_, [&](const c2::Path64& path)
                      { return IsHole(path) && -c2::Area(path) * kSquareMeters <= smallestHole; });
        return result;
    }

    std::vector<Area> Area::Pieces() const
    {
        c2::PolyTree64 tree;
        c2::Clipper64 clipper;
        clipper.AddSubject(paths_);
        clipper.Execute(c2::ClipType::Union, c2::FillRule::NonZero, tree);
        std::vector<Area> pieces;
        // Outlines, their holes, and the outlines that lie in those.
        const std::function<void(const c2::PolyPath64&)> collect = [&](const c2::PolyPath64& parent)
        {
            for (const auto& outline : parent)
            {
                Area& piece = pieces.emplace_back();
                piece.paths_.push_back(outline->Polygon());
                const std::size_t own = pieces.size() - 1;
                for (const auto& hole : *outline)
                {
                    pieces[own].paths_.push_back(hole->Polygon());
                    collect(*hole);
                }
            }
        };
        collect(tree);
        return pieces;
    }

    Area Area::Clipped(const Rectangle& rectangle) const
    {
        Area result;
        result.paths_ = c2::RectClip(ToRect(rectangle), paths_);
        return result;
    }

    double Area::SquareMeters() const
    {
        return c2::Area(paths_) * kSquareMeters;
    }

    double Area::EdgeLength() const
    {
        double length = 0.0;
        for (const c2::Path64& path : paths_)
        {
            length += IsHole(path) ? 0.0 : c2::Length(path, true);
        }
        return length / kPerMeter;
    }

    Rectangle Area::Bounds() const
    {
        const c2::Rect64 rect = c2::GetBounds(paths_);
        return {static_cast<float>(rect.left) * kMeter, static_cast<float>(rect.top) * kMeter,
                static_cast<float>(rect.right) * kMeter, static_cast<float>(rect.bottom) * kMeter};
    }

    bool Area::Contains(float x, float y) const
    {
        const c2::Point64 point = ToPoint(x, y);
        // Every outline around the point adds one, and every hole around it takes one away.
        int count = 0;
        for (const c2::Path64& path : paths_)
        {
            if (c2::PointInPolygon(point, path) != c2::PointInPolygonResult::IsOutside)
            {
                count += IsHole(path) ? -1 : 1;
            }
        }
        return count > 0;
    }

    Vec3 Area::PlaceInside() const
    {
        // The middle of the largest triangle lies well inside.
        const std::vector<Vec3> triangles = Triangles();
        Vec3 best;
        float largest = 0.0f;
        for (std::size_t i = 0; i < triangles.size(); i += 3)
        {
            const float size = std::fabs(Cross(triangles[i + 1] - triangles[i], triangles[i + 2] - triangles[i]).z);
            if (size > largest)
            {
                largest = size;
                best = (triangles[i] + triangles[i + 1] + triangles[i + 2]) * (1.0f / 3.0f);
            }
        }
        return best;
    }

    std::vector<Vec3> Area::Triangles() const
    {
        c2::Paths64 triangles;
        const c2::TriangulateResult result = c2::Triangulate(paths_, triangles, true);
        if (result != c2::TriangulateResult::success)
        {
            return {};
        }
        std::vector<Vec3> corners;
        corners.reserve(triangles.size() * 3);
        for (const c2::Path64& triangle : triangles)
        {
            for (const c2::Point64& corner : triangle)
            {
                corners.push_back({static_cast<float>(corner.x) * kMeter, static_cast<float>(corner.y) * kMeter, 0.0f});
            }
        }
        return corners;
    }
}
