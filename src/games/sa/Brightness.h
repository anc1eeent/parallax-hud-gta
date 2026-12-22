// The brightness setting, applied by the mod to the finished picture.
//
// The game changes the monitor's gamma instead, which does nothing in a window and which modern Windows
// can ignore in full screen too. The mod scales the colors of every frame just before it is shown, so the
// setting works everywhere, also from the stock menu. The game's gamma stays at its default.

#pragma once

namespace parallax::sa::brightness
{
    // Values of the game's setting (CMenuManager::m_nPrefsBrightness).
    inline constexpr int kMin = 0;
    inline constexpr int kNormal = 256; // the game's default: the picture is left as it is
    inline constexpr int kMax = 384;

    // Installs the hooks. Call once, after the game version check.
    void Install();
}
