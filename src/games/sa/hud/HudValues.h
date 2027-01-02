// What the HUD tells about the running game, read once per frame.

#pragma once

#include <RenderWare.h>

#include <optional>
#include <string>

#include "core/map/Follow.h"

namespace parallax::sa::hud
{
    struct Values
    {
        // From 0 to 1.
        float health = 0.0f;
        float armor = 0.0f; // 0 without any
        float stamina = 1.0f;
        float breath = 1.0f;

        long long money = 0;

        int stars = 0;
        int lostStars = 0;       // the police has lost the player and would come back with so many
        bool starsNew = false;   // they have just changed
        bool fights = false;     // aims, shoots or reloads

        int weapon = 0;
        RwRaster* weaponPicture = nullptr; // the game's own
        std::optional<int> magazine; // nothing for a weapon without magazines
        std::optional<int> reserve;  // nothing for a weapon without ammunition

        // For the small map.
        map::Followed player;
        float heading = 0.0f; // where the player looks: radians, counterclockwise from the north

        std::string zone; // as the game calls it
        std::string vehicle; // empty on foot
        bool helpShown = false; // a help box covers the top left corner
        bool asked = false;     // the player holds the key that shows everything
    };

    // Nothing if there is no player.
    std::optional<Values> Read();
}
