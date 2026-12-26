// What the keys, the mouse and a gamepad do on the map screen. MapScreen.h has the list of them.

#pragma once

#include "core/map/Camera.h"

namespace parallax::sa::map_screen
{
    struct State;

    // Call once per frame while the map is open.
    void HandleControls(State& state);

    // The width of the screen divided by its height.
    float Aspect();

    // Where the ring is: at the mouse, or in the middle of the screen while keys or a gamepad move the map.
    map::ScreenPoint Cursor(const State& state);

    // The place on the map that the ring points at.
    map::Vector PlaceUnderCursor(const State& state);
}
