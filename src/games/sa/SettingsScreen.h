// The settings screen, in the style of GTA 6's: tabs at the top, a list of options on the left, a
// description of the selected one on the right, prompts at the bottom right, over a green background
// with San Andreas silhouettes.
//
// Keyboard: Q / E switch tabs, Up / Down pick an option, Left / Right (or Enter) change it,
// Backspace or Esc goes back. Opened from the start screen with Z, or from the pause menu, always on
// the Controls tab, which looks different from the others (see ControlsTab.h).
//
// Not there yet: scanning for user tracks and the options for gamepad sticks (see
// docs/research/settings.md).

#pragma once

namespace parallax::sa::settings_screen
{
    // The screen the settings were opened from, and go back to.
    enum class Host
    {
        StartScreen,
        PauseMenu,
    };

    // Loads the background picture and registers drawing and input. Call once, after fonts::Install().
    void Install();

    void Open(Host host);
    bool IsOpen();

    // Draws the screen if it is open. Over the start screen this happens by itself. The pause menu calls it,
    // because the game doesn't draw its HUD, and the mod's screens with it, while a menu is open.
    void Draw();
}
