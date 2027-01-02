// Screen resolution and anti-aliasing, the two settings that restart Direct3D.
//
// Both work in two steps, like in the stock menu: the player first picks a value, which only changes
// what the settings screen shows, and then applies it. Values are indexes into the lists below.
// See docs/research/settings.md.

#pragma once

#include <string>

namespace parallax::sa::video_settings
{
    // Call once, after the game version check.
    void Install();

    // The mod Windowed Mode decides how large the picture is. If the game changes its video mode then, the window gets
    // larger than the screen, or so small that it can't be seen any more.
    bool IsWindowSetByMod();

    // The resolutions the game offers, from small to large.
    int ResolutionCount();
    std::string ResolutionLabel(int index); // "1920 × 1080"
    int PickedResolution();
    void PickResolution(int index);
    bool IsResolutionPending(); // picked, but not applied yet
    void ApplyResolution();
    void CancelResolution(); // back to the resolution in use

    // Anti-aliasing: 0 is off, then the graphics card's levels, up to 3 like in the stock menu.
    int AntiAliasingCount();
    int PickedAntiAliasing();
    void PickAntiAliasing(int index);
    bool IsAntiAliasingPending();
    void ApplyAntiAliasing();
    void CancelAntiAliasing();
}
