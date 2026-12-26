// Puts the roads into the scene, with everything that is painted on them: lines between the lanes, stripes along highways,
// the sleepers of railways, and dashes on the land above tunnels.

#pragma once

#include "core/bake/SceneBuilder.h"
#include "games/sa/bake/Ground.h"
#include "games/sa/bake/RoadLines.h"
#include "games/sa/bake/RoadShapes.h"
#include "games/sa/bake/Zones.h"

namespace parallax::sa::baker
{
    // `surface` is LightMaps::surface.
    void AddRoads(const RoadLines& lines, const RoadShapes& shapes, const Ground& ground, const HeightMap& surface,
                  const ZoneMap& zones, const Workers& workers, bake::SceneBuilder& scene);
}
