// The sea as three shapes, like on the map of GTA 6: shallow water along the coast, wider on beaches and in bays, then the
// middle, then the deep.

#pragma once

#include "core/bake/SceneBuilder.h"
#include "core/bake/Workers.h"
#include "games/sa/bake/Ground.h"
#include "games/sa/bake/WaterMap.h"
#include "games/sa/bake/Zones.h"

namespace parallax::sa::baker
{
    void AddSea(const Ground& ground, const WaterMap& water, const ZoneMap& zones, const Workers& workers,
                bake::SceneBuilder& scene);
}
