// How the map screen looks, after GTA 6's: a dark bar with the time at the top, the money below it, a ring in
// the middle that points at a place, the name of that place at the bottom left, prompts at the bottom right.
// In the greens and the gold of San Andreas.
//
// Only drawing. What the screen shows and what the keys do is in MapScreen.cpp.

#pragma once

#include <optional>
#include <span>
#include <string>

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

    struct View
    {
        std::string time;
        std::string money;
        std::string place;
        std::optional<PlayerMark> player;
        std::optional<render::Vec2> waypoint;
        render::Vec2 cursor;
        std::span<const widgets::Prompt> prompts; // from top to bottom
    };

    // The dark bar at the top hides the map behind it.
    inline constexpr float kBarHeight = 106.0f;

    // True if the cursor is on the pin of a waypoint, not only near its tip.
    bool IsOnWaypoint(render::Vec2 cursor, render::Vec2 waypoint);

    // Draws everything that lies over the map.
    void Draw(render::Painter& painter, const View& view);
}
