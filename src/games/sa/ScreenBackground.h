// The green background of the mod's full-screen pages, such as Settings and Load Game: a diagonal gradient
// with dark silhouettes in the bottom-right corner.

#pragma once

#include "core/render/Painter.h"

namespace parallax::sa::screen_background
{
    // Loads the picture. Call once, after the game version check.
    void Install();

    // `silhouettes` is how strongly the silhouettes show, from 0 to 1: less where text lies over them.
    void Draw(render::Painter& painter, float opacity, float silhouettes = 1.0f);
}
