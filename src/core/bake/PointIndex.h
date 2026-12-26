// Finds the points that lie near a place, as seen from above.

#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <utility>
#include <vector>

#include "core/Vec3.h"
#include "core/bake/Raster.h"

namespace parallax::bake
{
    class PointIndex
    {
    public:
        PointIndex() = default;

        explicit PointIndex(std::vector<Vec3> points) : points_(std::move(points)), first_(kCells * kCells + 1)
        {
            for (const Vec3& point : points_)
            {
                ++first_[CellOf(point)];
            }
            std::uint32_t total = 0;
            for (std::uint32_t& count : first_)
            {
                const std::uint32_t own = count;
                count = total;
                total += own;
            }
            order_.resize(points_.size());
            std::vector<std::uint32_t> next = first_;
            for (std::uint32_t i = 0; i < points_.size(); ++i)
            {
                order_[next[CellOf(points_[i])]++] = i;
            }
        }

        const std::vector<Vec3>& Points() const
        {
            return points_;
        }

        // Calls use(i, distance) for every point that is not farther than the radius. Heights don't count.
        template <typename Use>
        void ForEachWithin(const Vec3& place, float radius, Use&& use) const
        {
            if (points_.empty())
            {
                return;
            }
            const int left = Cell(place.x - radius);
            const int right = Cell(place.x + radius);
            const int top = Cell(place.y + radius);
            for (int y = Cell(place.y - radius); y <= top; ++y)
            {
                for (int x = left; x <= right; ++x)
                {
                    ForEachInCell(x, y, [&](std::uint32_t i)
                    {
                        const float distance = FlatDistance(points_[i], place);
                        if (distance <= radius)
                        {
                            use(i, distance);
                        }
                    });
                }
            }
        }

        struct Found
        {
            std::uint32_t point = 0;
            float distance = std::numeric_limits<float>::max();
        };

        // The nearest points, the first one first. Without enough points the last ones repeat.
        template <std::size_t Count>
        std::array<Found, Count> Nearest(const Vec3& place) const
        {
            std::array<Found, Count> found{};
            const int column = Cell(place.x);
            const int row = Cell(place.y);
            for (int ring = 0; ring < kCells; ++ring)
            {
                // Nothing in this ring of cells, or outside of it, can be nearer than this.
                const float closest = (static_cast<float>(ring) - 1.0f) * kCell;
                if (found[Count - 1].distance <= closest)
                {
                    break;
                }
                for (int y = std::max(0, row - ring); y <= std::min(kCells - 1, row + ring); ++y)
                {
                    const bool isWhole = y == row - ring || y == row + ring;
                    for (int x = column - ring; x <= column + ring; x += isWhole || ring == 0 ? 1 : 2 * ring)
                    {
                        if (x < 0 || x >= kCells)
                        {
                            continue;
                        }
                        ForEachInCell(x, y, [&](std::uint32_t i)
                        {
                            const Found candidate{i, FlatDistance(points_[i], place)};
                            if (candidate.distance < found[Count - 1].distance)
                            {
                                std::size_t at = Count - 1;
                                for (; at > 0 && candidate.distance < found[at - 1].distance; --at)
                                {
                                    found[at] = found[at - 1];
                                }
                                found[at] = candidate;
                            }
                        });
                    }
                }
            }
            for (std::size_t i = 1; i < Count; ++i)
            {
                if (found[i].distance == std::numeric_limits<float>::max())
                {
                    found[i] = found[i - 1];
                }
            }
            return found;
        }

    private:
        static constexpr float kCell = 16.0f; // meters
        static constexpr int kCells = static_cast<int>(kMapSide / kCell);

        static int Cell(float coordinate)
        {
            return std::clamp(PixelOf(coordinate, kCell), 0, kCells - 1);
        }

        static std::size_t CellOf(const Vec3& point)
        {
            return static_cast<std::size_t>(Cell(point.y)) * kCells + Cell(point.x);
        }

        template <typename Use>
        void ForEachInCell(int x, int y, Use&& use) const
        {
            const std::size_t cell = static_cast<std::size_t>(y) * kCells + x;
            for (std::uint32_t i = first_[cell]; i < first_[cell + 1]; ++i)
            {
                use(order_[i]);
            }
        }

        std::vector<Vec3> points_;
        std::vector<std::uint32_t> first_; // place in `order_` of the first point of each cell
        std::vector<std::uint32_t> order_;
    };
}
