// What the keys, the mouse and a gamepad do on the map screen. MapScreen.h has the list of them.

#pragma once

#include "core/map/Camera.h"
#include "core/render/Geometry.h"

namespace parallax::sa::map_screen
{
    struct State;

    // Call once per frame while the map is open.
    void HandleControls(State& state);

    // The width of the screen divided by its height.
    float Aspect();

    // Goes back from a list of the index to the one before, and closes the index after the first one. Returns false if
    // it is closed already.
    bool LeaveList(State& state);

    render::Vec2 MouseOnCanvas(const State& state);
    // The mouse has something to do with the index and not with the map.
    bool MouseOnIndex(const State& state);

    // Where the ring is: at the mouse, or in the middle of the screen while keys, a gamepad or the index move the map.
    map::ScreenPoint Cursor(const State& state);

    // The place on the map that the ring points at.
    map::Vector PlaceUnderCursor(const State& state);
}
