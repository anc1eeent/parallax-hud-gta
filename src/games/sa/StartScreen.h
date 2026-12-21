// The start screen drawn over the panorama: logo, tabs and action prompts, in the style of the
// Red Dead Redemption 2 main menu.
//
// Prototype: shapes are drawn with the render core, text still with the game's CFont, and actions
// only write to the log. The custom font, final layout and actions replace this in later issues.

#pragma once

namespace parallax::sa::start_screen
{
    // Registers drawing and input. Call once, after the game version check.
    void Install();
}
