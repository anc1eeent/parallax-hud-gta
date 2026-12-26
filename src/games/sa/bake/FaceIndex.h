// Finds the faces that lie at a place of the map, as seen from above.

#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "core/bake/Raster.h"
#include "games/sa/bake/World.h"

namespace parallax::sa::baker
{
    class FaceIndex
    {
    public:
        // `cell` is the side of the squares that the map is divided into, in meters. Only faces for which wanted(face) is
        // true are in the index.
        template <typename Wanted>
        FaceIndex(const World& world, int cell, Wanted&& wanted)
            : world_(&world), cell_(cell), side_(kMapSide / cell), first_(static_cast<std::size_t>(side_) * side_ + 1)
        {
            // Count, then fill.
            for (const bool fill : {false, true})
            {
                for (std::uint32_t face = 0; face < world.faces.size(); ++face)
                {
                    if (!wanted(face))
                    {
                        continue;
                    }
                    const Window box = CellsOf(world.At(face));
                    for (int y = box.bottom; y < box.top; ++y)
                    {
                        for (int x = box.left; x < box.right; ++x)
                        {
                            std::uint32_t& place = first_[static_cast<std::size_t>(y) * side_ + x];
                            if (fill)
                            {
                                faces_[place] = face;
                            }
                            ++place;
                        }
                    }
                }
                if (!fill)
                {
                    // From numbers of faces to the first place of each square.
                    std::uint32_t total = 0;
                    for (std::uint32_t& count : first_)
                    {
                        const std::uint32_t own = count;
                        count = total;
                        total += own;
                    }
                    faces_.resize(total);
                }
                else
                {
                    // Every place has moved to the end of its square, which is the start of the next one.
                    std::ranges::rotate(first_, first_.end() - 1);
                    first_[0] = 0;
                }
            }
        }

        // Calls use(face) once for every face whose box touches a window of the map, given in meters from its corner.
        template <typename Use>
        void ForEachIn(const Window& window, Use&& use) const
        {
            const Window cells = Clipped({window.left / cell_, window.bottom / cell_, (window.right - 1) / cell_ + 1,
                                          (window.top - 1) / cell_ + 1});
            for (int y = cells.bottom; y < cells.top; ++y)
            {
                for (int x = cells.left; x < cells.right; ++x)
                {
                    const std::size_t square = static_cast<std::size_t>(y) * side_ + x;
                    for (std::uint32_t i = first_[square]; i < first_[square + 1]; ++i)
                    {
                        // A face in several squares counts in the first of them that belongs to the window.
                        const Window box = CellsOf(world_->At(faces_[i]));
                        if (x == std::max(box.left, cells.left) && y == std::max(box.bottom, cells.bottom))
                        {
                            use(faces_[i]);
                        }
                    }
                }
            }
        }

        // Calls use(face) for every face that may lie above or below a point.
        template <typename Use>
        void ForEachAt(float x, float y, Use&& use) const
        {
            const int column = PixelOf(x, static_cast<float>(cell_));
            const int row = PixelOf(y, static_cast<float>(cell_));
            if (column < 0 || row < 0 || column >= side_ || row >= side_)
            {
                return;
            }
            const std::size_t square = static_cast<std::size_t>(row) * side_ + column;
            for (std::uint32_t i = first_[square]; i < first_[square + 1]; ++i)
            {
                use(faces_[i]);
            }
        }

    private:
        Window Clipped(const Window& cells) const
        {
            return {std::max(0, cells.left), std::max(0, cells.bottom), std::min(side_, cells.right),
                    std::min(side_, cells.top)};
        }

        Window CellsOf(const Triangle& triangle) const
        {
            const auto& [a, b, c] = triangle;
            const float cell = static_cast<float>(cell_);
            return Clipped({PixelOf(std::min({a.x, b.x, c.x}), cell), PixelOf(std::min({a.y, b.y, c.y}), cell),
                            PixelOf(std::max({a.x, b.x, c.x}), cell) + 1, PixelOf(std::max({a.y, b.y, c.y}), cell) + 1});
        }

        const World* world_;
        int cell_;
        int side_;
        std::vector<std::uint32_t> first_; // place of the first face of each square, and the end of the last
        std::vector<std::uint32_t> faces_;
    };
}
