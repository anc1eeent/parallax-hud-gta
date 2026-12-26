// The course of every road and railway, from the network that the traffic of the game follows.
//
// The nodes of the network are far apart and don't know how wide a road is or where it lies exactly. So the lines are
// drawn as smooth curves through them, and then follow the tarmac of the game: their height, their width on both sides,
// and the places where they run through a tunnel.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "core/Vec3.h"
#include "core/bake/Workers.h"
#include "core/files/Paths.h"
#include "games/sa/bake/Ground.h"
#include "games/sa/bake/Parts.h"
#include "games/sa/bake/SurfaceFinder.h"
#include "games/sa/bake/World.h"

namespace parallax::sa::baker
{
    enum class RoadKind : std::uint8_t
    {
        Dirt,
        Road,
        Highway,
        Rail,
    };

    struct RoadLine
    {
        RoadKind kind = RoadKind::Road;
        std::vector<Vec3> points; // about every three meters
        // How far the road reaches from the line to the left and to the right, at each point.
        std::vector<float> left;
        std::vector<float> right;
        std::vector<std::uint8_t> isTunnel; // at each point
        std::vector<int> sheet;             // 0 on the ground, 1 for what passes above that, and so on: see RoadShapes
        float width = 0.0f;                 // the usual one of its kind
        float length = 0.0f;
        int lanes = 1; // in both directions together
        bool isTwoWay = true;
        std::array<bool, 2> isDead{}; // whether it ends without another road, at the start and at the end
        std::array<bool, 2> isCut{};  // whether it went on there, but not as a road

        std::size_t Size() const
        {
            return points.size();
        }
    };

    struct RoadLines
    {
        std::vector<RoadLine> lines;
        std::vector<Vec3> junctions; // where three or more roads meet
    };

    // Everything that can carry a road.
    SurfaceFinder MakeGroundFinder(const World& world, const Parts& parts);

    // `surfaces` come from the function above.
    RoadLines FindRoadLines(const World& world, const Ground& ground, const Parts& parts,
                            const std::vector<std::uint8_t>& visible, const SurfaceFinder& surfaces,
                            const files::RoadNetwork& network, const std::vector<std::vector<Vec3>>& tracks,
                            const Workers& workers);

    // Parts of a line with the same value: calls use(first, end) for each of them.
    template <typename Values, typename Use>
    void ForEachRun(const Values& values, Use&& use)
    {
        for (std::size_t first = 0; first < values.size();)
        {
            std::size_t end = first + 1;
            while (end < values.size() && values[end] == values[first])
            {
                ++end;
            }
            use(first, end);
            first = end;
        }
    }

    // The direction of a line at each point, seen from above, with the length 1.
    std::vector<Vec3> DirectionsOf(const std::vector<Vec3>& points);

    // The places of the points along the line, in meters from its start.
    std::vector<float> DistancesAlong(const std::vector<Vec3>& points);
}
