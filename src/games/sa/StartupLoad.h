// At startup, decides what the start screen stands on: the panorama world, which the game then loads instead of waiting
// in its own start menu, or that menu with nothing in it. Also finds the saves that Continue and Load Game can load.

#pragma once

#include <optional>
#include <vector>

#include "games/sa/SaveInfo.h"

namespace parallax::sa::startup
{
    // Registers the event handlers. Call once, after the game version check.
    void Install();

    // The player has chosen the start menu without the panorama. Then no world is loaded for it: the game waits in its own
    // start menu, and the mod's start screen takes that menu's place (see StartScreen.h).
    bool UsesSimpleMenu();

    // From the simple start menu to the panorama, when the player has switched it on there: the game leaves its start menu
    // and loads the world that it would have loaded at startup. Returns false if the panorama isn't available.
    bool SwitchToPanorama();

    // Call when the game leaves the simple start menu to load a world and the mod's loading screen is up. Without this, the
    // game would show its own loading pictures too, and play its loading tune.
    void HideLoadingScreen();

    struct SaveSlot
    {
        int slot = 0;                   // 1-8, or game_start::kAutosaveSlot
        std::optional<save::Info> info; // nothing if the file can't be read
    };

    // The saves there are, the most recent first. Found at startup and by Refresh().
    const std::vector<SaveSlot>& Saves();

    // Looks for the saves again: the player may have saved since.
    void Refresh();

    // Moves the save in this slot to the Recycle Bin and looks for the saves again. Returns false if
    // Windows refuses.
    bool Delete(int slot);

    // The slot of the save written most recently, which can be the autosave; nothing if there are no saves.
    std::optional<int> MostRecentSaveSlot();

    // What that save says about the moment it was made; nothing if there is no save or it can't be read.
    const std::optional<save::Info>& MostRecentSave();
}
