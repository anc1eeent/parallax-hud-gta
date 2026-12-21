// A test panel for the render core, toggled with F9 in Debug builds. It shows every kind of shape the
// Painter can draw, a marker at each canvas anchor, and the outline of the 1920x1080 reference area, so
// the layout can be compared across resolutions and aspect ratios.

#pragma once

namespace parallax::sa::render_test
{
    // Registers drawing and the F9 toggle. Call once, after the game version check. Debug builds only.
    void Install();
}
