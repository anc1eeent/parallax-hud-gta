// The live world behind the start screen. At startup the game starts a new game with the story
// on hold: the world loads and runs, but no mission, cutscene or phone call ever starts.
// Continue, Load Game and New Game restart the game the normal way, and the story runs again.

#pragma once

namespace parallax::sa::panorama
{
    // Installs the hook that can hold the story scripts. Call once, after the game version check.
    void Install();

    // Call right before the startup new game begins loading. Returns false if the story can't be held,
    // in which case the panorama must not be used.
    bool PrepareWorld();

    // Call on the first frame after the world has loaded: hides the player, sets the scene, takes the camera.
    void OnWorldReady();

    bool IsActive();
}
