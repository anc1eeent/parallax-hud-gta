// How the map screen looks, after GTA 6's: a dark bar with the time at the top, the money below it, a ring in
// the middle that points at a place and a box that tells about it, the name of the district at the bottom left,
// prompts at the bottom right. In the greens and the gold of San Andreas.
//
// Only drawing. What the screen shows and what the keys do is in MapScreen.cpp.

#pragma once

#include <optional>
#include <span>
#include <string>
#include <vector>

#include "core/render/Geometry.h"
#include "core/render/Painter.h"
#include "games/sa/Widgets.h"

namespace parallax::sa::map_screen
{
    struct PlayerMark
    {
        render::Vec2 position; // on the canvas, as all positions here
        float angle = 0.0f;    // where the player looks on the screen: radians, clockwise from the top
    };

    // What the ring points at: a box beside the ring.
    struct Card
    {
        std::string title;
        std::string text; // may be empty
        std::string distance; // from the player, under the ring
    };

    struct View
    {
        std::string time;
        std::string money;
        std::string place;
        std::optional<Card> card;
        std::optional<PlayerMark> player;
        std::optional<render::Vec2> waypoint;
        std::optional<render::Vec2> waypointRing; // instead, around the icon that the waypoint is at
        render::Vec2 cursor; // the middle of the ring
        std::optional<render::Vec2> pointer; // the tip of an arrow, while the mouse is over the index
        std::span<const widgets::Prompt> prompts; // from top to bottom
        // How far the index covers the left side: the bar makes way for it, from 0 to 1.
        float indexOpened = 0.0f;
        float indexWidth = 0.0f;
    };

    // The dark bar at the top hides the map behind it.
    inline constexpr float kBarHeight = 106.0f;

    // Adds the parts of the canvas that the texts around the map, the card and the pins take: names on the map keep away
    // from them.
    void AddFrameAreas(const render::Painter& painter, const View& view, std::vector<render::Rect>& areas);

    // True if the cursor is on the pin of a waypoint, not only near its tip.
    bool IsOnWaypoint(render::Vec2 cursor, render::Vec2 waypoint);
    // Where the ring goes to close around that pin.
    render::Vec2 WaypointCenter(render::Vec2 waypoint);
    bool IsOnPlayer(render::Vec2 cursor, render::Vec2 player);

    // From the back to the front: the player and the waypoint, the texts around the map, and what the player points
    // with. The marks of the game go before the first one, the index between the last two.
    void DrawPlaces(render::Painter& painter, const View& view);
    void DrawFrame(render::Painter& painter, const View& view);
    void DrawPointer(render::Painter& painter, const View& view);
}
