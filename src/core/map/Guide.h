// Leads the player along a route: which part of it is still ahead, how far away the player is from it, and where the next
// turn is.
//
// Only mathematics: nothing here depends on a game or on Direct3D.

#pragma once

#include <cstddef>
#include <optional>
#include <span>
#include <vector>

#include "core/map/Camera.h"

namespace parallax::map
{
    class Guide
    {
    public:
        // `junctions` are the places on the route where the player can choose: only there a bend is a turn.
        void Start(std::vector<Vector> points, std::span<const Vector> junctions);
        void Clear();

        bool Empty() const
        {
            return points_.size() < 2;
        }

        // Finds the player on the route. Call once per frame. Returns how far away from it the player is, in meters.
        float Follow(const Vector& player);

        // Meters to the end.
        float Left() const;

        // The route from the player on, at most this many meters of it. One of its points is `stop` meters away.
        std::vector<Vector> Ahead(float meters, float stop = 0.0f) const;

        struct Turn
        {
            float distance = 0.0f; // meters to it
            float angle = 0.0f;    // radians: to the right above zero, to the left below
        };
        // The next one. Nothing if the player only has to go straight on.
        std::optional<Turn> NextTurn() const;

    private:
        struct Bend
        {
            float along; // meters from the beginning of the route
            float angle;
        };

        Vector At(float along) const;

        std::vector<Vector> points_;
        std::vector<float> along_; // of every point
        std::vector<Bend> turns_;
        std::size_t segment_ = 0; // that the player is on
        float passed_ = 0.0f;     // meters
    };
}
