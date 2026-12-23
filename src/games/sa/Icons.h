// The mod's own icons: white pictures from the ParallaxHUD/ui/icons folder, tinted when drawn.
// They are made by tools/art/menu_icons.py.

#pragma once

#include "core/render/Color.h"
#include "core/render/Geometry.h"
#include "core/render/Painter.h"

namespace parallax::sa::icons
{
    enum class Icon
    {
        Map,
        Game,
        Brief,
        Stats,
        Settings,
        Quit,
    };

    // Loads the icons. Call once, after the game version check.
    void Install();

    // Draws an icon over `rect`. The filled version marks the selected item. Draws nothing if the icon's
    // file is missing.
    void Draw(render::Painter& painter, const render::Rect& rect, Icon icon, bool filled, render::Color color);
}
