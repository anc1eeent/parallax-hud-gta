// Reads a scene file back into memory, to look at what the baker has written.

#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "core/Vec3.h"
#include "core/bake/Grid.h"
#include "core/map/SceneFormat.h"

namespace parallax::test
{
    struct Tile
    {
        map::TileHeader header;
        std::vector<map::Part> parts;
        std::vector<map::Vertex> vertices;
        std::vector<std::uint16_t> indices;
    };

    struct BarTile
    {
        map::BarHeader header;
        std::vector<map::BarPart> parts;
        std::vector<map::BarVertex> vertices;
        std::vector<std::uint16_t> indices;
    };

    struct Scene
    {
        map::FileHeader header;
        bake::Grid<float> ground;
        bake::Grid<float> obstacles;
        std::vector<bake::Grid<std::uint8_t>> light; // all levels
        std::vector<Tile> tiles;
        std::vector<bake::Grid<std::uint8_t>> patterns; // the largest level of each
        std::vector<BarTile> bars;
        float surfaceCell;
        bake::Grid<std::int16_t> surface;
        std::vector<Vec3> junctions;
        std::vector<map::Road> roads;
        std::vector<Vec3> points;

        // How many triangles a layer has, in one detail. Also checks that all of their corners exist.
        std::size_t CountTriangles(map::Detail detail, map::Layer layer) const;
    };

    // Throws std::runtime_error if the file doesn't follow the format or is longer than it should be.
    Scene ReadScene(const std::string& data);
}
