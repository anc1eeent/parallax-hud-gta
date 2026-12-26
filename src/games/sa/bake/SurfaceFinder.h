// Answers how high the ground is at a place. Where a bridge passes over a street there are several answers, so the
// question always comes with a height to look near.

#pragma once

#include <cmath>
#include <cstdint>
#include <limits>

#include "games/sa/bake/FaceIndex.h"
#include "games/sa/bake/World.h"

namespace parallax::sa::baker
{
    class SurfaceFinder
    {
    public:
        static constexpr std::uint32_t kNone = std::numeric_limits<std::uint32_t>::max();

        struct Hit
        {
            float z = 0.0f;
            std::uint32_t face = kNone;

            explicit operator bool() const
            {
                return face != kNone;
            }
        };

        template <typename Wanted>
        SurfaceFinder(const World& world, Wanted&& wanted) : world_(&world), index_(world, kCell, wanted)
        {
        }

        // The surface whose height at this place is the nearest to `z`, if it is less than `reach` away.
        Hit Nearest(float x, float y, float z, float reach) const
        {
            return Nearest(x, y, z, reach, [](std::uint32_t) { return true; });
        }

        // The same among the faces for which suits(face) is true.
        template <typename Suits>
        Hit Nearest(float x, float y, float z, float reach, Suits&& suits) const
        {
            Hit best;
            float distance = reach;
            index_.ForEachAt(x, y, [&](std::uint32_t face)
            {
                float height = 0.0f;
                if (suits(face) && HeightOf(face, x, y, height) && std::fabs(height - z) < distance)
                {
                    distance = std::fabs(height - z);
                    best = {height, face};
                }
            });
            return best;
        }

        // The highest surface.
        Hit Top(float x, float y) const
        {
            Hit best;
            index_.ForEachAt(x, y, [&](std::uint32_t face)
            {
                float height = 0.0f;
                if (HeightOf(face, x, y, height) && (!best || height > best.z))
                {
                    best = {height, face};
                }
            });
            return best;
        }

    private:
        static constexpr int kCell = 4; // meters

        // False if the face doesn't lie above or below this place.
        bool HeightOf(std::uint32_t face, float x, float y, float& height) const
        {
            constexpr float kTolerance = 1e-4f;
            const auto [a, b, c] = world_->At(face);
            const float area = (b.y - c.y) * (a.x - c.x) + (c.x - b.x) * (a.y - c.y);
            if (std::fabs(area) < 1e-6f)
            {
                return false;
            }
            const float shareA = ((b.y - c.y) * (x - c.x) + (c.x - b.x) * (y - c.y)) / area;
            const float shareB = ((c.y - a.y) * (x - c.x) + (a.x - c.x) * (y - c.y)) / area;
            const float shareC = 1.0f - shareA - shareB;
            if (shareA < -kTolerance || shareB < -kTolerance || shareC < -kTolerance)
            {
                return false;
            }
            height = shareA * a.z + shareB * b.z + shareC * c.z;
            return true;
        }

        const World* world_;
        FaceIndex index_;
    };
}
