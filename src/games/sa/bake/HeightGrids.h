// The heights that the map asks for while it is shown: where the camera may be, and how high the ground is at a place.

#pragma once

#include "core/bake/Grid.h"
#include "core/bake/Workers.h"
#include "games/sa/bake/Ground.h"
#include "games/sa/bake/WaterMap.h"

namespace parallax::sa::baker
{
    // Both grids for the camera are a little larger than the map, with squares of this side in meters.
    inline constexpr int kCameraCell = 16;

    // The ground without small steps, for the place that the camera looks at.
    Grid<float> MakeCalmGround(const Ground& ground);

    // How high the camera must stay: the tallest thing near a place, with a slope around it that the camera climbs in
    // time. `tops` are LightMaps::tops.
    Grid<float> MakeObstacles(const Grid<float>& tops);

    // The height of the ground or the water as it is, for everything that lies on the map.
    inline constexpr int kSurfaceCell = 8;
    Grid<float> MakeSurface(const Ground& ground, const WaterMap& water, const Workers& workers);
}
