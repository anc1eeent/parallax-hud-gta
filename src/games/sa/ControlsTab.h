// The Controls tab of the settings screen, after the Control Scheme tab of GTA 6: on the left the scheme and
// the situations, on the right the keyboard and the mouse with the keys of the chosen situation. Below them are
// the actions, where every key can be changed.
//
// The settings screen draws the header and the tabs around it, and passes the keys on (see SettingsScreen.cpp).

#pragma once

#include <span>

#include "core/render/Painter.h"
#include "games/sa/Widgets.h"

namespace parallax::sa::controls_tab
{
    // Goes back to the first row of the list. Call when the tab opens or closes.
    void Reset();

    // Reads the keys for this frame. Returns false if the settings screen should handle them: Back, the next
    // tab or Restore.
    bool HandleInput();

    void Draw(render::Painter& painter, float opacity);

    std::span<const widgets::Prompt> Prompts();
}
