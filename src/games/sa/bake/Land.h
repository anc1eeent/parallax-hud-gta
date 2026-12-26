// The mesh of the land: the ground, the rocks and the level plates of the game, cut into the zones. Also the bridges, and
// the lakes above the sea.

#pragma once

#include <cstdint>
#include <vector>

#include "core/bake/SceneBuilder.h"
#include "core/bake/Workers.h"
#include "games/sa/bake/Ground.h"
#include "games/sa/bake/Parts.h"
#include "games/sa/bake/WaterMap.h"
#include "games/sa/bake/World.h"
#include "games/sa/bake/Zones.h"

namespace parallax::sa::baker
{
    // The heights of the finished shapes, for the light and for everything that lies on them.
    struct LandHeights
    {
        static constexpr float kCell = 1.5f; // meters
        static constexpr int kSide = 4096;   // cells
        static_assert(kCell * kSide == kMapSide);

        static constexpr std::int16_t kNone = INT16_MIN;

        HeightMap land;
        HeightMap decks; // the highest bridge
    };

    // `plates` come from FindPlates.
    LandHeights AddLand(const World& world, const Ground& ground, const Parts& parts, const std::vector<std::uint8_t>& plates,
                        const WaterMap& water, const ZoneMap& zones, const Workers& workers, bake::SceneBuilder& scene);
}
