// Copies the picture the game is drawing into memory, scaled down.

#pragma once

#include <optional>

#include "core/render/Pixels.h"

namespace parallax::sa
{
    // What the game has drawn of the current frame so far, `height` pixels high and in the proportions of
    // the screen. Returns nothing, and writes the reason to the log, if Direct3D refuses a step.
    //
    // Waits for the graphics card to finish the frame: fine for a single picture, too slow for every frame.
    // Nothing is left behind on the graphics card, so there is nothing to restore after Alt+Tab.
    std::optional<render::Pixels> CaptureFrame(int height);
}
