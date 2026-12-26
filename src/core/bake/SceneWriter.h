// Writes the scene file of the 3D map: see core/map/SceneFormat.h.

#pragma once

#include <array>
#include <cstdint>
#include <ostream>
#include <vector>

#include "core/Vec3.h"
#include "core/bake/Grid.h"
#include "core/bake/SceneBuilder.h"
#include "core/bake/Simplify.h"
#include "core/map/SceneFormat.h"

namespace parallax::bake
{
    // A flat sheet with the pattern of thin bars.
    struct BarSheet
    {
        struct PatternPlace
        {
            float u = 0.0f;
            float v = 0.0f;
        };

        Shape corners;
        std::array<std::uint32_t, 3> colors;
        std::array<PatternPlace, 3> places; // of the corners
        std::uint32_t pattern = 0;
    };

    struct Bars
    {
        std::vector<Grid<std::uint8_t>> patterns; // squares: how solid the bars are at each point
        std::vector<BarSheet> sheets;
    };

    // The roads between junctions, for finding the way.
    struct RoadGraph
    {
        std::vector<Vec3> junctions;
        std::vector<map::Road> roads;
        std::vector<Vec3> points;
    };

    // Everything beside the tiles.
    struct SceneExtras
    {
        std::uint64_t source = 0; // what the scene was made from
        std::uint32_t waterColor = 0;
        // Heights in meters, for squares of gridCell. Both grids have the same size.
        float gridCell = 0.0f;
        Grid<float> ground;
        Grid<float> obstacles;
        Grid<std::uint8_t> light; // its side is a power of two
        Bars bars;
        float surfaceCell = 0.0f; // meters
        Grid<float> surface;
        RoadGraph roads;
    };

    void WriteScene(std::ostream& file, const SceneBuilder& tiles, const SceneExtras& extras);
}
