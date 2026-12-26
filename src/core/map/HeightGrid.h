// Heights of the map on a square grid, centered on the middle of the map.

#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

namespace parallax::map
{
    // Blends between the middles of the cells.
    struct HeightGrid
    {
        int side = 0;
        float cell = 0.0f;
        std::vector<float> values;

        float At(float x, float y) const
        {
            const float limit = static_cast<float>(side) - 1.001f;
            const float gx = std::clamp(x / cell + (side - 1) * 0.5f, 0.0f, limit);
            const float gy = std::clamp(y / cell + (side - 1) * 0.5f, 0.0f, limit);
            const int ix = static_cast<int>(gx);
            const int iy = static_cast<int>(gy);
            const float* row = values.data() + static_cast<std::ptrdiff_t>(iy) * side + ix;
            const float fx = gx - ix;
            return std::lerp(std::lerp(row[0], row[1], fx), std::lerp(row[side], row[side + 1], fx), gy - iy);
        }
    };

    struct Heights
    {
        HeightGrid ground;    // without small steps, for the camera
        HeightGrid obstacles; // the tallest things, with slopes around them: see MakeCamera
        HeightGrid surface;   // the ground as it is, for what lies on it
    };
}
