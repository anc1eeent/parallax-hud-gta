// Measures what the HUD costs, for the decision about the live map in the corner: a line in the log every few seconds and
// a panel on the screen. Part of the prototype.

#pragma once

#include "core/render/Painter.h"
#include "games/sa/hud/HudValues.h"

namespace parallax::sa::hud_meter
{
    // Call once per frame that shows the HUD. `mode` is the name of the way it is shown, `parts` how long everything but the
    // small map took, both in seconds.
    void CountFrame(const char* mode, const hud::Values& values, float seconds, float parts);

    void TogglePanel();
    void DrawPanel(render::Painter& painter);
}
