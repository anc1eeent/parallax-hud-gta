// The settings screen, in the style of GTA 6's: tabs at the top, a list of options on the left, a
// description of the selected one on the right, prompts at the bottom right, over a green background
// with San Andreas silhouettes.
//
// Keyboard: Q / E switch tabs, Up / Down pick an option, Left / Right (or Enter) change it,
// Backspace or Esc goes back. Opened from the start screen with Z.
//
// Prototype: no mouse yet, and resolution, anti-aliasing, the radio station, user tracks and key
// bindings come later (see docs/research/settings.md).

#pragma once

namespace parallax::sa::settings_screen
{
    // Loads the background picture and registers drawing and input. Call once, after fonts::Install().
    void Install();

    void Open();
    bool IsOpen();
}
