// Starting, saving and leaving the game from the mod's own screens, through the same paths the stock menu uses:
// to start, the menu only sets a few flags, and the game's main loop then restarts into the chosen world.

#pragma once

namespace parallax::sa::game_start
{
    // The autosave has the file of a ninth slot, GTASAsf9.b, which the game itself doesn't have.
    inline constexpr int kAutosaveSlot = 9;

    // Makes the game able to load the autosave. Call once, after the game version check.
    void Install();

    // False if that wasn't possible. Then there is no autosave: nobody could load it.
    bool CanAutosave();

    // Loads a save slot (1-8, or the autosave), as the stock Load Game does. Returns false, and changes nothing, if the
    // slot is empty or the save is damaged.
    bool LoadSave(int slot);

    // Saves the game into a slot (1-8), over the save that is in it, as the stock Save Game does. Returns false if the
    // game couldn't write the file.
    bool SaveGame(int slot);

    // Writes the autosave. Unlike SaveGame() it isn't a rest in a safehouse: no time passes, and nobody notices. If it
    // fails, the autosave before stays. Call only while the player stands on the street and nothing goes on.
    bool Autosave();

    // Starts a new game, as the stock New Game does.
    void StartNewGame();

    // Tells the game to leave the menu and build a new world: what the stock menu does first for New Game
    // and Load Game. Unlike the stock menu it keeps the radio station chosen in the settings, which the
    // game would replace with a random one.
    void PrepareNewWorld();

    // Closes the game, as the stock Quit Game does.
    void QuitToDesktop();
}
