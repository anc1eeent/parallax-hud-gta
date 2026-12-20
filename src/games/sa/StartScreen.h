// The start screen drawn over the panorama: logo, tabs and action prompts, in the style of the
// Red Dead Redemption 2 main menu.
//
// Prototype: drawn with the game's own CSprite2d and CFont, and actions only write to the log.
// The real renderer, font, layout and actions replace this in later issues.

#pragma once

namespace parallax::sa::start_screen
{
    // Registers drawing and input. Call once, after the game version check.
    void Install();
}
