// Finds the ground among the triangles of the world: everything that one can walk or drive to without climbing a wall.
//
// The game doesn't know what is ground and what is a house. But it has thousands of points where people walk and cars
// drive. Whatever can be reached from them without a step is ground; a surface that no way leads to is a roof.

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

#include "core/Vec3.h"
#include "core/bake/Grid.h"
#include "core/bake/Workers.h"
#include "core/files/Paths.h"
#include "games/sa/bake/WaterMap.h"
#include "games/sa/bake/World.h"

namespace parallax::sa::baker
{
    // What covers a place of the land, as seen from above.
    enum class Cover : std::uint8_t
    {
        Unknown,
        Tarmac,
        Rail,
        Paved,
        Green,
        Dry,
        Sand,
        Earth,
        Rock,
        RedRock,
        Field,
    };

    Cover CoverOf(const WorldTexture& texture);

    // Heights on a grid with one value per meter.
    inline constexpr float kHeightStep = 1.0f / 32.0f;
    using HeightMap = bake::Grid<std::int16_t>;

    inline std::int16_t PackHeight(float height)
    {
        return static_cast<std::int16_t>(std::lround(std::clamp(height, -1000.0f, 1000.0f) / kHeightStep));
    }

    struct Ground
    {
        enum FaceFlag : std::uint8_t
        {
            kGround = 1,
            kDeck = 2, // a bridge or an upper street, with other ground or water below; also has kGround
        };

        std::vector<std::uint8_t> faces; // FaceFlag for each face of the world

        HeightMap heights;            // of the land, and of the water where there is no land
        bake::Grid<std::uint8_t> land;  // 1 for land, 0 for water
        bake::Grid<std::uint8_t> cover; // Cover

        float HeightAt(int x, int y) const
        {
            return heights.Near(x, y) * kHeightStep;
        }

        float HeightAt(const Vec3& place) const
        {
            return HeightAt(bake::PixelOf(place.x), bake::PixelOf(place.y));
        }
    };

    // `tracks` are the railways: bridges that only trains use are ground as well.
    Ground FindGround(const World& world, const files::RoadNetwork& roads, const std::vector<std::vector<Vec3>>& tracks,
                      const WaterMap& water, const Workers& workers);
}
