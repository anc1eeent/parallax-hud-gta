// How the pause menu looks: the GTA 6 layout, a panel on the left with the logo and a list of items, over
// the blurred game. In San Andreas' colors: the greens of the settings screen.
//
// Only drawing. What the items are and what they do is in PauseMenu.cpp.

#pragma once

#include <optional>
#include <span>

#include "core/render/Geometry.h"
#include "core/render/Painter.h"
#include "games/sa/Icons.h"
#include "games/sa/Localization.h"
#include "games/sa/Widgets.h"

namespace parallax::sa::pause_menu
{
    struct RowView
    {
        localization::Text label;
        std::optional<icons::Icon> icon;
    };

    struct View
    {
        // The name of the page; the main page has none and shows the game's logo instead.
        std::optional<localization::Text> heading;
        std::span<const RowView> rows;
        int selected = 0;
        // Where the white bar is, counted in rows. It is between two rows while it moves from one to another.
        float highlight = 0.0f;
        std::span<const widgets::Prompt> prompts;
        // From 0 (just opened) to 1 (fully open).
        float open = 1.0f;
    };

    // The area of a row on the canvas, for drawing it and for finding what the mouse points at. Pages with
    // a heading have their rows closer together.
    render::Rect RowArea(bool hasHeading, float row);

    // Draws the whole screen, the blurred game included.
    void Draw(render::Painter& painter, const View& view);
}
