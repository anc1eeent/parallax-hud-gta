// Keeps CLEO+ from crashing the game while it draws an item that a script has attached to a person or an object.
//
// Several items can share one model, and CLEO+ counts how many do. When a person or an object goes, CLEO+ removes its items.
// If the script then removes one of them again, it is counted twice, and the model can go while other items still use it.
// CLEO+ doesn't notice and crashes at CLEO+.cleo+0x13d3e (people) or +0x13a50 (objects).
//
// The mod looks at the items first. One whose model is gone is hidden, and the log says so.
//
// After the fix by sdksahintr-lab: https://github.com/anc1eeent/parallax-hud-gta/issues/140

#pragma once

namespace parallax::sa::cleo_plus_fix
{
    // Call once, after the game version check.
    void Install();
}
