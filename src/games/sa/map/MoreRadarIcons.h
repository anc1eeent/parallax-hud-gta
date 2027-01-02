// The places of the "More Radar Icons" CLEO mod. It draws them with CLEO+, which the game's list of radar marks
// knows nothing about, so the map reads the mod's own config file and picks entries as its script does.

#pragma once

#include <string>
#include <vector>

namespace parallax::sa::more_radar_icons
{
    struct Place
    {
        float x = 0.0f;
        float y = 0.0f;
        int sprite = 0;       // a radar icon of the game, or 0
        bool picture = false; // or a picture of the mod, which the map draws in its own style
        std::string name;     // of the picture
    };

    // Nothing if the mod is not installed or its script is not running.
    std::vector<Place> Read();
}
