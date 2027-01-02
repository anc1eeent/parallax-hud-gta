// What the map shows of the running game: the player, the waypoint, the clock and the money.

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

    struct Place
    {
        float x = 0.0f;
        float y = 0.0f;

        bool operator==(const Place&) const = default;
    };

    // The waypoint is the game's own, the one that its stock map sets: the radar shows it, saves keep it, and
    // other mods find it.
    std::optional<Place> Waypoint();
    // There is only one, so a new one replaces the old one. Returns false if the game has no room for it.
    bool SetWaypoint(Place place);
    void RemoveWaypoint();
    // What the game calls it, in its language.
    std::string WaypointName();

    // "420 m" or "1.25 km" for a length in meters. Feet and miles in the American version of the game, as in its
    // own texts.
    std::string Distance(float meters);
    // The same for what comes nearer all the time: in steps, so that the number doesn't flicker.
    std::string RoughDistance(float meters);

    // "08:01"
    std::string Time();
    // From 0 to 24.
    float Hour();

    // "$64,020"
    std::string Money();
    std::string Dollars(long long amount);
}
