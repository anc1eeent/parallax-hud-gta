// At startup, starts the panorama world instead of waiting in the stock start menu,
// and finds the save that Continue will load.

#pragma once

namespace parallax::sa::startup
{
    // Registers the event handlers. Call once, after the game version check.
    void Install();
}
