// The marks that the game has on its radar and on its stock map, and those that scripts add with CLEO+, for the 3D map.
//
// The world stands still while the map is open, so they are read once, when it opens. They follow the rules
// of the stock map: what that one hides is hidden here too. The small map on the HUD reads them in every frame.

#pragma once

#include <string>
#include <vector>

#include "core/render/Color.h"
#include "games/sa/map/MapIcons.h"

struct RwTexture;

namespace parallax::sa::blips
{
    // The parts of the map's index. Where marks crowd, the earlier part is the more important one.
    enum class Section
    {
        Missions,
        Personal,
        Activities,
        AmmuNation,
        Vehicles,
        Style,
        Food,
        Services,
        Count,
    };

    struct Blip
    {
        float x = 0.0f;
        float y = 0.0f;
        float z = 0.0f;
        int sprite = 0; // eRadarSprite; 0 for a mark that is only a color, or has a picture of its own
        RwTexture* picture = nullptr; // of a script, in place of a sign
        Section section = Section::Missions;
        map_icons::Shape shape = map_icons::Shape::Square;
        render::Color color;
        std::string name; // as the game calls such a mark, in its language
        // Of the icon. The players and vehicles of a server are many and stand close together: they are small, take no
        // room from other marks and aren't in the index.
        float size = 1.0f;

        bool IsSmall() const
        {
            return size < 1.0f;
        }
        bool nearOnly = false; // the radar shows it only while the player is near
    };

    // Everything that the stock map would show now, except the player and the waypoint. The most important marks
    // come first.
    std::vector<Blip> Read();

    // The same for the radar, by its own rules. Nobody reads a name there, so the marks have none.
    std::vector<Blip> ReadForRadar();
}
