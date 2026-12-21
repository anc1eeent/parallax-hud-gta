// At startup, starts the panorama world instead of waiting in the stock start menu,
// and finds the save that Continue will load.

#pragma once

#include <optional>

namespace parallax::sa::startup
{
    // Registers the event handlers. Call once, after the game version check.
    void Install();

    // The save slot (1-8) written most recently, found at startup; nothing if there are no saves.
    std::optional<int> MostRecentSaveSlot();
}
