// The start screen drawn over the panorama: logo, tabs and action prompts, in the style of the
// Red Dead Redemption 2 main menu.
//
// Prototype: the layout is a placeholder until the mockups, and Load Game only writes to the log.
// Z opens the settings screen (SettingsScreen.h).

#pragma once

namespace parallax::sa::start_screen
{
    // Registers drawing and input. Call once, after the game version check and fonts::Install().
    void Install();
}
