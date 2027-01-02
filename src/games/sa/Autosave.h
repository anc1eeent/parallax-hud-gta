// Saves the game by itself, into a slot of its own: after a mission and, if the player wants it, every few minutes.
//
// It waits for a quiet moment, one that a save can go on from: the player stands in the street, and nothing goes on.
// The game's eight slots are never touched.

#pragma once

namespace parallax::sa::autosave
{
    // Registers the event handlers. Call once, after the game version check and game_start::Install().
    void Install();
}
