// Houses, bridges and other structures: the visible faces of the game, with less detail and in a few flat colors.

#pragma once

#include <cstdint>
#include <vector>

#include "core/bake/SceneBuilder.h"
#include "core/bake/Workers.h"
#include "core/files/Level.h"
#include "games/sa/bake/Ground.h"
#include "games/sa/bake/Parts.h"
#include "games/sa/bake/World.h"

namespace parallax::sa::baker
{
    // Level surfaces of structures that lie on the ground, such as the paving around a house: 1 for each such face. The
    // map draws them as a part of the land.
    std::vector<std::uint8_t> FindPlates(const World& world, const Ground& ground, const Parts& parts);

    void AddBuildings(const World& world, const Ground& ground, const Parts& parts, const std::vector<std::uint8_t>& plates,
                      const std::vector<files::Entrance>& entrances, const Workers& workers, bake::SceneBuilder& scene);
}
