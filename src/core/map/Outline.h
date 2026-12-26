// Lines around areas that are made of rectangles, and lines that lie on the ground.

#pragma once

#include <functional>
#include <vector>

#include "core/map/Camera.h"
#include "core/map/HeightGrid.h"

namespace parallax::map
{
    struct GroundPoint
    {
        float x = 0.0f;
        float y = 0.0f;
    };

    // The borders of everything for which `inside` is true: one closed line for each piece and for each hole in it.
    // `xs` and `ys` are all coordinates where the answer can change. Sharp corners are cut off by up to `cut` meters.
    std::vector<std::vector<GroundPoint>> TraceBorders(std::vector<float> xs, std::vector<float> ys,
                                                       const std::function<bool(float x, float y)>& inside, float cut);

    // The same line on the ground, with enough points to follow its hills.
    std::vector<Vector> LayOnGround(const std::vector<GroundPoint>& line, bool closed, const HeightGrid& ground);
}
