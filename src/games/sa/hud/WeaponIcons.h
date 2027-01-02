// The mod's own pictures of the weapons, drawn by tools/art/weapon_icons.py: one file for each weapon, named after its
// number in the game.

#pragma once

#include <optional>

#include "core/render/Painter.h"

namespace parallax::sa::weapon_icons
{
    // Call once, after the game version check.
    void Install();

    // Draws a weapon with its right end at `right`. Returns how high the picture is, or nothing if there is none for this
    // weapon: another mod may have added it.
    std::optional<float> Draw(render::Painter& painter, float right, float top, int weapon, float opacity);
}
