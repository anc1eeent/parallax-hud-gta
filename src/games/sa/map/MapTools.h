// Tools for testing the map, in Debug builds only. F11 shows the speed and the place on the screen, M writes
// the exact view to the log, so a flaw found in a test can be drawn again from the same side. The average
// speed goes to the log every two seconds, and so does every movement of the mouse wheel.

#pragma once

#include "core/map/Camera.h"
#include "core/map/Renderer.h"
#include "core/render/Painter.h"

namespace parallax::sa::map_tools
{
    // Call when the map opens.
    void Reset();

    void HandleInput(const map::View& view);

    // Call once per frame. `units` is what the mouse sent, 120 for a notch; `notches` is what the map made of it.
    void CountWheel(float units, float notches, float distance, float seconds);

    // Where the time goes, in seconds.
    struct FrameTimes
    {
        float frame = 0.0f;    // the whole frame of the game
        float scene = 0.0f;    // drawing the land with the lines on it
        float contents = 0.0f; // names, marks and texts
    };

    // Call once per frame, after the map has been drawn.
    void CountFrame(const map::View& view, const map::Renderer& renderer, const FrameTimes& times);

    void DrawPanel(render::Painter& painter, const map::View& view, const map::Renderer& renderer);
}
