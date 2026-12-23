// The live world behind the start screen. At startup the game starts a new game with the story
// on hold: the world loads and runs, but no mission, cutscene or phone call ever starts.
// Continue, Load Game and New Game restart the game the normal way, and the story runs again.
//
// What the camera shows is a scene (see Scenes.h): a place, a time of day and the weather.

#pragma once

#include "games/sa/Scenes.h"

namespace parallax::sa::panorama
{
    // The scene's shots, one per start screen page.
    enum class View
    {
        Main,
        Story,
    };

    // Installs the hook that can hold the story scripts. Call once, after the game version check.
    void Install();

    // Call right before the startup new game begins loading. Returns false if the story can't be held,
    // in which case the panorama must not be used.
    bool PrepareWorld();

    // Call on the first frame after the world has loaded: hides the player, takes the camera and shows
    // the scene chosen for this start.
    void OnWorldReady();

    // Cuts to a scene, on its main shot, at the setup's time and weather. The clock stands still while
    // the panorama is on, so the light stays as the scene intends.
    void Show(const scenes::Setup& setup);

    // The scene on screen.
    const scenes::Setup& Current();

    // Flies the camera from the current shot to another shot of the same scene, easing in and out.
    void FlyTo(View view, float durationMs);

    bool IsActive();

    // True from the request for the panorama world until the game restarts into the player's own one: as
    // IsActive(), but also while the world is still loading. The pause menu must not open during that time.
    bool HoldsGame();
}
