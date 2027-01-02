// The road network of the map, and the shortest way through it.
//
// Only mathematics: nothing here depends on a game or on Direct3D.

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "core/map/Camera.h"
#include "core/map/SceneFormat.h"

namespace parallax::map
{
    struct Route
    {
        std::vector<Vector> points;
        float length = 0.0f; // meters
        std::vector<Vector> junctions; // on the way, where the driver has a choice
    };

    class Roads
    {
    public:
        Roads() = default;
        Roads(std::vector<Vector> junctions, std::vector<Road> roads, std::vector<Vector> points);

        bool Empty() const
        {
            return roads_.empty();
        }

        // The shortest way for a car between the places on the roads that are the nearest to these two. It respects
        // one-way roads as long as there is another way. Some paths over fields and yards aren't connected to the other
        // roads; they only count if both places are at the same one. Nothing if there are no roads.
        std::optional<Route> FindRoute(const Vector& from, const Vector& to) const;

    private:
        // A place on a road.
        struct Spot
        {
            std::uint32_t road = 0;
            std::uint32_t segment = 0; // between which two points
            Vector place{};
            float along = 0.0f; // meters from the beginning of the road
        };

        // A way to leave a junction.
        struct Exit
        {
            std::uint32_t road;
            bool forth;
        };

        struct NearSpot
        {
            Spot spot;
            float distance; // meters; longer for roads that aren't drawn
        };

        // Finds out which roads are connected.
        void FindNetworks();
        // The nearest spot of every network.
        std::vector<NearSpot> FindSpots(const Vector& place) const;
        float Cost(const Road& road, bool forth) const;
        // Adds a part of a road to a route: from one spot to another, or to an end of the road where there is none.
        void Append(Route& route, std::uint32_t road, bool forth, const Spot* start, const Spot* end) const;

        std::vector<Vector> junctions_;
        std::vector<Road> roads_;
        std::vector<Vector> points_;
        std::vector<Exit> exits_; // of all junctions, one junction after the other
        std::vector<std::uint32_t> firstExit_; // of every junction, and the end of the last one
        std::vector<std::uint32_t> networks_;  // of every road: roads with the same number are connected
        std::uint32_t networkCount_ = 0;
    };
}
