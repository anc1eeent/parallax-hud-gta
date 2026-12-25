// What the map shows of the running game: the player, the clock, the money and the names of places.

#pragma once

#include <optional>
#include <string>

namespace parallax::sa::game_info
{
    struct Player
    {
        float x = 0.0f;
        float y = 0.0f;
        float z = 0.0f;
        // Where the player looks, in radians counterclockwise from the north.
        float heading = 0.0f;
    };

    // Inside a building this is the place of its door: interiors lie high above the map.
    Player FindPlayer();

    // True while a mission or a script keeps every mark off the map, or has taken the player to a place that isn't
    // on it.
    bool MarksHidden();

    // The name of the district, in the game's language. Over the sea it is the name of the state.
    std::string PlaceName(float x, float y, float z);

    // "08:01"
    std::string Time();

    // "$64,020"
    std::string Money();
}
