// At startup, starts the panorama world instead of waiting in the stock start menu,
// and finds the saves that Continue and Load Game can load.

#pragma once

#include <optional>
#include <vector>

#include "games/sa/SaveInfo.h"

namespace parallax::sa::startup
{
    // Registers the event handlers. Call once, after the game version check.
    void Install();

    struct SaveSlot
    {
        int slot = 0;                   // 1-8
        std::optional<save::Info> info; // nothing if the file can't be read
    };

    // The saves there are, the most recent first. Found at startup and by Refresh().
    const std::vector<SaveSlot>& Saves();

    // Looks for the saves again: the player may have saved since.
    void Refresh();

    // Moves the save in this slot (1-8) to the Recycle Bin and looks for the saves again. Returns false if
    // Windows refuses.
    bool Delete(int slot);

    // The save slot (1-8) written most recently; nothing if there are no saves.
    std::optional<int> MostRecentSaveSlot();

    // What that save says about the moment it was made; nothing if there is no save or it can't be read.
    const std::optional<save::Info>& MostRecentSave();
}
