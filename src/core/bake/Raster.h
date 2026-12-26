// Draws triangles from above onto the grid of the map.
//
// The map is a square around the middle of the world. All its pictures have their first row in the south and their first
// column in the west. Whether a pixel belongs to a triangle only depends on its middle and never on the window that is
// being drawn, so neighboring pieces of the map fit together.

#pragma once

#include <algorithm>
#include <cmath>

#include "core/Vec3.h"

namespace parallax::bake
{
    // The side of the map and the place of its south-western corner, in meters.
    inline constexpr int kMapSide = 6144;
    inline constexpr float kMapStart = -kMapSide / 2.0f;

    // A part of a picture of the map, in pixels.
    struct Window
    {
        int left = 0;
        int bottom = 0;
        int right = 0; // the first column and row after it
        int top = 0;

        int Width() const
        {
            return right - left;
        }

        int Height() const
        {
            return top - bottom;
        }

        bool Contains(int x, int y) const
        {
            return x >= left && x < right && y >= bottom && y < top;
        }

        // The same window with a margin, as far as the picture reaches.
        Window Grown(int margin, int side) const
        {
            return {std::max(0, left - margin), std::max(0, bottom - margin), std::min(side, right + margin),
                    std::min(side, top + margin)};
        }
    };

    // The pixel that a coordinate lies in.
    inline int PixelOf(float coordinate, float cell = 1.0f)
    {
        return static_cast<int>(std::floor((coordinate - kMapStart) / cell));
    }

    // Calls use(y, first, last, z, slope) for every row of pixels of a triangle: the pixels from `first` to `last`
    // belong to it, the first one has the height z, and every next one is higher by `slope`.
    template <typename Use>
    void ForEachSpan(const Vec3& a, const Vec3& b, const Vec3& c, float cell, const Window& window, Use&& use)
    {
        // Pixels whose middle lies on an edge belong to both triangles, so there are never gaps between them.
        constexpr float kTolerance = 1e-5f;
        const float scale = 1.0f / cell;
        const float ax = (a.x - kMapStart) * scale;
        const float ay = (a.y - kMapStart) * scale;
        const float bx = (b.x - kMapStart) * scale;
        const float by = (b.y - kMapStart) * scale;
        const float cx = (c.x - kMapStart) * scale;
        const float cy = (c.y - kMapStart) * scale;
        const float area = (by - cy) * (ax - cx) + (cx - bx) * (ay - cy);
        if (std::fabs(area) < 1e-7f)
        {
            return;
        }
        const int bottom = std::max(window.bottom, static_cast<int>(std::ceil(std::min({ay, by, cy}) - 0.5f)));
        const int top = std::min(window.top - 1, static_cast<int>(std::floor(std::max({ay, by, cy}) - 0.5f)));
        const int left = std::max(window.left, static_cast<int>(std::ceil(std::min({ax, bx, cx}) - 0.5f)));
        const int right = std::min(window.right - 1, static_cast<int>(std::floor(std::max({ax, bx, cx}) - 0.5f)));
        if (bottom > top || left > right)
        {
            return;
        }

        // How much of each corner a pixel has: the first two change by these steps from one pixel to the next.
        const float factor = 1.0f / area;
        const float stepA = (by - cy) * factor;
        const float stepB = (cy - ay) * factor;
        const float stepC = -stepA - stepB;
        const float riseA = (cx - bx) * factor;
        const float riseB = (ax - cx) * factor;
        const float slope = stepA * (a.z - c.z) + stepB * (b.z - c.z);
        const float middle = static_cast<float>(left) + 0.5f - cx;
        for (int y = bottom; y <= top; ++y)
        {
            const float up = static_cast<float>(y) + 0.5f - cy;
            const float shareA = stepA * middle + riseA * up;
            const float shareB = stepB * middle + riseB * up;
            const float shareC = 1.0f - shareA - shareB;
            // The pixels where none of the shares is negative.
            float first = 0.0f;
            float last = static_cast<float>(right - left);
            const auto limit = [&](float share, float step)
            {
                if (step > 0.0f)
                {
                    first = std::max(first, std::ceil((-kTolerance - share) / step));
                }
                else if (step < 0.0f)
                {
                    last = std::min(last, std::floor((-kTolerance - share) / step));
                }
                else if (share < -kTolerance)
                {
                    last = -1.0f;
                }
            };
            limit(shareA, stepA);
            limit(shareB, stepB);
            limit(shareC, stepC);
            if (first <= last)
            {
                const float z = c.z + shareA * (a.z - c.z) + shareB * (b.z - c.z) + first * slope;
                use(y, left + static_cast<int>(first), left + static_cast<int>(last), z, slope);
            }
        }
    }

    // Calls use(x, y, z) for every pixel of a triangle.
    template <typename Use>
    void ForEachPixel(const Vec3& a, const Vec3& b, const Vec3& c, float cell, const Window& window, Use&& use)
    {
        ForEachSpan(a, b, c, cell, window, [&use](int y, int first, int last, float z, float slope)
        {
            for (int x = first; x <= last; ++x, z += slope)
            {
                use(x, y, z);
            }
        });
    }
}
