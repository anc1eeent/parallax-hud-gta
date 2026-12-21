// The start screen drawn over the panorama: logo, tabs and action prompts, in the style of the
// Red Dead Redemption 2 main menu.
//
// Prototype: the layout and the actions are placeholders (actions only write to the log). The final
// layout comes from the mockups, and the actions from the start screen tasks.

#pragma once

namespace parallax::sa::start_screen
{
    // Registers drawing and input. Call once, after the game version check and fonts::Install().
    void Install();
}
