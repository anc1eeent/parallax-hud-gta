// The way from the player to the waypoint: along the roads, and straight on where there are none.

#pragma once

#include <vector>

#include "core/map/Camera.h"
#include "core/map/Overlay.h"
#include "core/map/Scene.h"

namespace parallax::sa
{
    struct Way
    {
        std::vector<map::Vector> points;
        float length = 0.0f; // meters
        std::vector<map::Vector> junctions; // see map::Route
    };

    Way FindWay(const map::Scene& scene, const map::Vector& player, float x, float y);

    // How a way looks on a map: in the color of the waypoint's pin, on a dark line that sets it off from white roads.
    std::vector<map::Line> LinesOf(std::vector<map::Vector> points);
}
