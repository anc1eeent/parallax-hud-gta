// The fog over the parts of the state where the player has never been.
//
// The game remembers 100 squares, 600 meters wide, and its stock map draws those that the player hasn't visited as
// plain dark squares. Here they are one fog with uneven, soft edges, like in GTA 6.

#pragma once

#include <optional>
#include <span>
#include <vector>

#include "core/map/Outline.h"

namespace parallax::sa
{
    class Fog
    {
    public:
        // Reads where the player has been. Call when the map opens. The game notes a new square up to five seconds late,
        // so the place where the player is now counts as well; none if that isn't on the map.
        void Read(std::optional<map::GroundPoint> player);
        // For a map without fog.
        void Clear()
        {
            density_.clear();
        }

        // There is none: the player has seen most of the state, or doesn't want it.
        bool Empty() const
        {
            return density_.empty();
        }

        // How dense it is, from 0 to 1, at places in a row: the first one, and then one after every `step` meters to
        // the east.
        void Densities(float x, float y, float step, std::span<float> result) const;

        // Nothing can be seen at this place.
        bool Hides(float x, float y) const;

    private:
        std::vector<float> density_; // on a grid; empty without fog
    };
}
