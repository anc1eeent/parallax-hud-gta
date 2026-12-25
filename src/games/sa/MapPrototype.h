// Research for the 3D map (issue #58): shows the baked scene of San Andreas over the game, to see how it
// looks, how it zooms and how fast it draws. Toggled with F11 in Debug builds, on the start screen or in
// the game. Throwaway code: the real map gets its own renderer.

#pragma once

namespace parallax::sa::map_prototype
{
    // Registers drawing and the keys. Call once, after the game version check and after the mod's own
    // screens, so the map is drawn over them. Debug builds only.
    void Install();
}
