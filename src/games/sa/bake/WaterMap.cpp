#include "games/sa/bake/WaterMap.h"

#include <algorithm>
#include <cstddef>
#include <utility>

namespace parallax::sa::baker
{
    namespace
    {
        // Missions have some water high in the sky.
        constexpr float kSky = 900.0f;
    }

    WaterMap::WaterMap(std::vector<files::WaterShape> shapes) : shapes_(std::move(shapes))
    {
        std::erase_if(shapes_, [](const files::WaterShape& shape) { return shape.corners[0].z >= kSky; });
        for (const files::WaterShape& shape : shapes_)
        {
            bake::Window box{bake::kMapSide, bake::kMapSide, 0, 0};
            for (const Vec3& corner : shape.corners)
            {
                const int x = bake::PixelOf(corner.x);
                const int y = bake::PixelOf(corner.y);
                box = {std::min(box.left, x), std::min(box.bottom, y), std::max(box.right, x + 1), std::max(box.top, y + 1)};
            }
            boxes_.push_back(box);
        }
    }

    template <typename Use>
    void WaterMap::ForEachRow(const files::WaterShape& shape, float cell, const bake::Window& window, Use&& use)
    {
        const auto row = [&use](int y, int first, int last, float, float) { use(y, first, last); };
        const std::vector<Vec3>& corners = shape.corners;
        bake::ForEachSpan(corners[0], corners[1], corners[2], cell, window, row);
        if (corners.size() == 4)
        {
            // The corners of a quadrangle stand in two rows and not around it.
            bake::ForEachSpan(corners[1], corners[3], corners[2], cell, window, row);
        }
    }

    bake::Grid<float> WaterMap::Draw(const bake::Window& window, float cell) const
    {
        bake::Grid<float> heights(window.Width(), window.Height(), kNoWater);
        for (std::size_t i = 0; i < shapes_.size(); ++i)
        {
            const bake::Window& box = boxes_[i];
            const auto toMeters = [cell](int pixels) { return static_cast<float>(pixels) * cell; };
            const auto isBefore = [&](int end, int start) { return static_cast<float>(end) <= toMeters(start); };
            const auto isAfter = [&](int start, int end) { return static_cast<float>(start) >= toMeters(end); };
            if (isAfter(box.left, window.right) || isBefore(box.right, window.left) || isAfter(box.bottom, window.top) ||
                isBefore(box.top, window.bottom))
            {
                continue;
            }
            const float height = shapes_[i].corners[0].z;
            ForEachRow(shapes_[i], cell, window, [&](int y, int first, int last)
            {
                float* row = heights.Row(y - window.bottom) - window.left;
                for (int x = first; x <= last; ++x)
                {
                    row[x] = std::max(row[x], height);
                }
            });
        }
        return heights;
    }

    float WaterMap::At(int x, int y) const
    {
        float height = kNoWater;
        for (std::size_t i = 0; i < shapes_.size(); ++i)
        {
            if (boxes_[i].Contains(x, y) && shapes_[i].corners[0].z > height)
            {
                ForEachRow(shapes_[i], 1.0f, {x, y, x + 1, y + 1}, [&](int, int, int) { height = shapes_[i].corners[0].z; });
            }
        }
        return height;
    }
}
