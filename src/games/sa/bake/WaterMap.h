// Where the game has water, and how high it stands there.

#pragma once

#include <vector>

#include "core/bake/Grid.h"
#include "core/bake/Raster.h"
#include "core/files/Paths.h"

namespace parallax::sa::baker
{
    // The height that stands for "no water here".
    inline constexpr float kNoWater = -1e9f;

    class WaterMap
    {
    public:
        explicit WaterMap(std::vector<files::WaterShape> shapes);

        // The height of the highest water at each pixel of a window of the map, or kNoWater. `cell` is the side of a pixel
        // in meters.
        bake::Grid<float> Draw(const bake::Window& window, float cell = 1.0f) const;

        // The same for one meter.
        float At(int x, int y) const;

        const std::vector<files::WaterShape>& Shapes() const
        {
            return shapes_;
        }

    private:
        // Calls use(y, first, last) for the pixels of a shape.
        template <typename Use>
        static void ForEachRow(const files::WaterShape& shape, float cell, const bake::Window& window, Use&& use);

        std::vector<files::WaterShape> shapes_;
        std::vector<bake::Window> boxes_; // in meters from the corner of the map
    };
}
