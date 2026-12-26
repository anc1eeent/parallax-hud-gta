// The way from the player to the waypoint: along the roads, and straight on where there are none.

#pragma once

#include <vector>

#include "core/map/Camera.h"
#include "core/map/Scene.h"

namespace parallax::sa
{
    struct Way
    {
        std::vector<map::Vector> points;
        float length = 0.0f; // meters
    };

    Way FindWay(const map::Scene& scene, const map::Vector& player, float x, float y);
}
