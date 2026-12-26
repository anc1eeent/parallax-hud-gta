#include "games/sa/bake/HeightGrids.h"

#include <algorithm>
#include <array>
#include <cmath>

#include "core/bake/Filters.h"
#include "core/bake/Tiles.h"

namespace parallax::sa::baker
{
    namespace
    {
        constexpr int kCells = kMapSide / kCameraCell;
        constexpr int kAround = 8; // cells beside the map
    }

    Grid<float> MakeCalmGround(const Ground& ground)
    {
        Grid<float> result(kCells + 2 * kAround, kCells + 2 * kAround);
        for (int y = 0; y < kMapSide; ++y)
        {
            float* out = result.Row(y / kCameraCell + kAround) + kAround;
            for (int x = 0; x < kMapSide; ++x)
            {
                if (ground.land.At(x, y) != 0)
                {
                    out[x / kCameraCell] += std::max(ground.HeightAt(x, y), 0.0f) / (kCameraCell * kCameraCell);
                }
            }
        }
        bake::Blur(result, 3.2f);
        return result;
    }

    Grid<float> MakeObstacles(const Grid<float>& tops)
    {
        constexpr float kReach = 320.0f; // meters
        constexpr float kAtFullHeight = 34.0f;
        constexpr float kSlope = 1.15f;
        constexpr int kSteps = static_cast<int>(kReach) / kCameraCell;
        Grid<float> result(kCells + 2 * kAround, kCells + 2 * kAround);
        for (int dy = -kSteps; dy <= kSteps; ++dy)
        {
            for (int dx = -kSteps; dx <= kSteps; ++dx)
            {
                const float distance = std::hypot(static_cast<float>(dx), static_cast<float>(dy)) * kCameraCell;
                const float drop = std::max(distance - kAtFullHeight, 0.0f) * kSlope;
                // Every square looks at the one that lies this far away from it.
                for (int y = 0; y < result.Height(); ++y)
                {
                    const int from = y + dy - kAround;
                    if (from < 0 || from >= kCells)
                    {
                        continue;
                    }
                    const float* in = tops.Row(from) + (dx - kAround);
                    float* out = result.Row(y);
                    const int first = std::max(kAround - dx, 0);
                    const int end = std::min(kAround - dx + kCells, result.Width());
                    for (int x = first; x < end; ++x)
                    {
                        out[x] = std::max(out[x], in[x] - drop);
                    }
                }
            }
        }
        return result;
    }

    Grid<float> MakeSurface(const Ground& ground, const WaterMap& water, const Workers& workers)
    {
        constexpr int kSide = kMapSide / kSurfaceCell;
        constexpr int kCount = kSurfaceCell * kSurfaceCell;
        Grid<float> result(kSide, kSide);
        bake::ForEachTile(workers, 768, [&](const Window& window)
        {
            const Grid<float> level = water.Draw(window);
            for (int y = window.bottom; y < window.top; y += kSurfaceCell)
            {
                for (int x = window.left; x < window.right; x += kSurfaceCell)
                {
                    std::array<float, kCount> heights{};
                    for (int i = 0; i < kCount; ++i)
                    {
                        const int px = x + i % kSurfaceCell;
                        const int py = y + i / kSurfaceCell;
                        const float height = ground.land.At(px, py) != 0 ? ground.HeightAt(px, py)
                                                                         : level.At(px - window.left, py - window.bottom);
                        heights[i] = std::max(height, 0.0f);
                    }
                    // Not the average: at the foot of a wall the lower half counts for nothing.
                    constexpr float kPlace = 0.7f * (kCount - 1);
                    constexpr int kLower = static_cast<int>(kPlace);
                    std::ranges::sort(heights);
                    result.At(x / kSurfaceCell, y / kSurfaceCell) =
                        std::lerp(heights[kLower], heights[kLower + 1], kPlace - static_cast<float>(kLower));
                }
            }
        });
        return result;
    }
}
