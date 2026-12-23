// The start screen drawn over the panorama: logo and action prompts, in the style of the
// Red Dead Redemption 2 main menu.
//
// Story leads to Continue, Load Game and New Game. Load Game is the mod's own screen (LoadScreen.h)
// and Z opens the settings screen (SettingsScreen.h); the panorama keeps running behind both.

#pragma once

namespace parallax::sa::start_screen
{
    // Registers drawing and input. Call once, after the game version check and fonts::Install().
    void Install();
}
