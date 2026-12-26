// The road network for finding the way: connections and directions from the game's own nodes, the course of the roads from
// the lines of the map.

#pragma once

#include <vector>

#include "core/bake/SceneWriter.h"
#include "core/files/Paths.h"
#include "games/sa/bake/RoadLines.h"

namespace parallax::sa::baker
{
    bake::RoadGraph MakeRoadGraph(const files::RoadNetwork& network, const std::vector<RoadLine>& lines);
}
