// Starting and leaving the game from the mod's own screens, through the same paths the stock menu uses:
// the menu only sets a few flags, and the game's main loop then restarts into the chosen world.

#pragma once

namespace parallax::sa::game_start
{
    // Loads a save slot (1-8), as the stock Load Game does. Returns false, and changes nothing, if the
    // slot is empty or the save is damaged.
    bool LoadSave(int slot);

    // Starts a new game, as the stock New Game does.
    void StartNewGame();

    // Closes the game, as the stock Quit Game does.
    void QuitToDesktop();
}
