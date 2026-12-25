// The map screen: San Andreas in 3D, opened from the pause menu in place of the stock map page.
//
// Like the settings, it covers the pause menu's own page. For the game the pause menu stays open all the
// time, so the world stands still and isn't drawn behind the map.
//
// Keyboard: W A S D or the arrows move the map, + and - zoom, Q and E turn it, T switches between the 3D and
// the 2D view, Home shows the whole state.

#pragma once

namespace parallax::sa::map_screen
{
    // Registers the event handlers. Call once, after the game version check.
    void Install();

    // Opens the map above the player. Returns false if there is no map to show, because its scene file is
    // missing or can't be used; the stock page is then the better choice.
    bool Open();

    // Does nothing if the map isn't open.
    void Close();

    bool IsOpen();

    // Call both once per frame while the map is open. Leaving the map is up to the menu.
    void HandleInput();
    void Draw();
}
