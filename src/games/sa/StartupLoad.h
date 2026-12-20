// Loads the most recent save at startup, so the start screen can show the live world behind it.

#pragma once

namespace parallax::sa::startup
{
    // Registers the event handlers. Call once, after the game version check.
    void Install();
}
