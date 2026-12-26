// The ways through the world of the game: its road network, the footpaths, the tracks of the trains and the water.

#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string_view>
#include <vector>

#include "core/Vec3.h"
#include "core/files/Bytes.h"
#include "core/files/Level.h"

namespace parallax::files
{
    struct RoadNode
    {
        Vec3 position;
        bool highway = false;
    };

    // A piece of road between two nodes. The first one always has the lower number.
    struct RoadLink
    {
        std::uint32_t first = 0;
        std::uint32_t second = 0;
        int lanes = 0;       // in both directions together
        bool twoWay = false; // cars drive in both directions
        // The same for finding the way, from the first node to the second and back.
        int forth = 0;
        int back = 0;
    };

    struct RoadNetwork
    {
        std::vector<RoadNode> nodes; // without the ones for boats
        std::vector<RoadLink> links; // sorted by their nodes, each pair only once
        std::vector<Vec3> footpaths; // the nodes of people on foot
    };

    // The game keeps its paths in 64 squares, nodes0.dat to nodes63.dat. An empty square means a missing or damaged file.
    inline constexpr int kPathSquares = 64;
    RoadNetwork ReadRoadNetwork(const std::vector<std::vector<std::byte>>& squares);
    RoadNetwork ReadRoadNetwork(const Archives& archives);

    // The points of a railway, in the order of the trains.
    std::vector<Vec3> ReadTrack(std::string_view text);

    // All railways and tram lines of the game. Files that are missing are left out.
    std::vector<std::vector<Vec3>> ReadTracks(const std::filesystem::path& game);

    // A surface of water: a triangle or a quadrangle, whose corners stand in rows.
    struct WaterShape
    {
        std::vector<Vec3> corners;
    };

    std::vector<WaterShape> ReadWater(std::string_view text);
}
