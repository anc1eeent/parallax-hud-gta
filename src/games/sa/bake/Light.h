// The light on everything that lies flat: the shape of the hills, a narrow shade at the foot of walls, and the short
// shadows that walls cast.

#pragma once

#include <cstdint>
#include <vector>

#include "core/bake/Workers.h"
#include "games/sa/bake/Ground.h"
#include "games/sa/bake/Land.h"
#include "games/sa/bake/Parts.h"
#include "games/sa/bake/RoadShapes.h"
#include "games/sa/bake/WaterMap.h"
#include "games/sa/bake/World.h"
#include "games/sa/bake/Zones.h"

namespace parallax::sa::baker
{
    struct LightMaps
    {
        static constexpr int kTopCell = 16; // meters

        // For squares of LandHeights::kCell. Level ground in the sun has the value 128.
        Grid<std::uint8_t> light;

        // What hides the roads below it, for the same squares: the land, and bridges as wide as an apron.
        HeightMap surface;

        // The height of the tallest thing in each square of kTopCell, and at least the sea.
        Grid<float> tops;
    };

    LightMaps MakeLight(const World& world, const Ground& ground, const Parts& parts, const std::vector<std::uint8_t>& plates,
                        const RoadShapes& roads, const LandHeights& heights, const WaterMap& water, const ZoneMap& zones,
                        const Workers& workers);
}
