// Tools for testing the map, in Debug builds only. F11 shows the speed and the place on the screen, M writes
// the exact view to the log, so a flaw found in a test can be drawn again from the same side. The average
// speed goes to the log every two seconds.

#pragma once

#include "core/map/Camera.h"
#include "core/map/Renderer.h"
#include "core/render/Painter.h"

namespace parallax::sa::map_tools
{
    // Call when the map opens.
    void Reset();

    void HandleInput(const map::View& view);

    // Call once per frame, after the map has been drawn. `seconds` is the length of the whole frame,
    // `mapSeconds` the part of it that drawing the map took.
    void CountFrame(const map::View& view, const map::Renderer& renderer, float seconds, float mapSeconds);

    void DrawPanel(render::Painter& painter, const map::View& view, const map::Renderer& renderer);
}
