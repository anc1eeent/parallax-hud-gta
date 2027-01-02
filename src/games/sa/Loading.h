// The loading screen: a picture of the place, the name of the mission and what it is about, and a line that grows while
// the game loads. It covers everything from the menu to the first frame of the new world. The game itself shows a black
// screen for all that time.
//
// The game loads in one go, without drawing. So the mod draws a frame of its own now and then, from the functions of the
// game that load one piece after another. How far the line is comes from the same pieces. When a world goes and another one
// comes in its place, no new frames are drawn: the last one stays until the new world is there.

#pragma once

namespace parallax::sa::loading
{
    // Installs the hooks. Call once, after the game version check.
    void Install();

    enum class Arrival
    {
        Soft,   // the menu goes on for a moment, and the screen fades in over it
        AtOnce, // the loading begins with the next frame
    };

    // Puts the screen up. Call before the game is asked to load, and outside of drawing.
    void ShowSave(int slot, Arrival arrival); // 1-8
    void ShowNewGame(Arrival arrival);
    void ShowPanorama(Arrival arrival); // the world behind the start screen

    // The game couldn't begin to load, so the menu stays.
    void Cancel();

    // From the call that puts it up until the last bit of it has faded out over the world.
    bool IsActive();
}
