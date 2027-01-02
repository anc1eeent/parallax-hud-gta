// The map screen: San Andreas in 3D, opened from the pause menu in place of the stock map page.
//
// Like the settings, it covers the pause menu's own page. For the game the pause menu stays open all the
// time, so the world stands still and isn't drawn behind the map.
//
// A ring points at a place: at the mouse, or in the middle of the screen while keys or a gamepad move the map.
//
//              Move               Zoom       Turn          2D / 3D              Go to the player    Waypoint
//   Keyboard   W A S D, arrows    + and -    Z and X       T                    C                   Enter
//   Mouse      drag, left button  wheel      drag, right                                            click
//   Gamepad    left stick         triggers   right stick   press right stick    press left stick    X (Square)
//
// At the left is an index of everything on the map; see MapIndex.h for its keys. The bar at the top has the tabs of the
// pause menu, which changes them (see Tabs.h).

#pragma once

namespace parallax::map
{
    struct Scene;
}

namespace parallax::sa::map_screen
{
    // Registers the event handlers. Call once, after the game version check.
    void Install();

    // Opens the map above the player. While the 3D map is being made, or if it can't be, this is a flat one with a note
    // about that; the 3D map then takes its place without closing the screen. Returns false if there is none at all, and
    // the stock page is the only choice.
    bool Open();

    // Does nothing if the map isn't open.
    void Close();

    bool IsOpen();

    // True while the flat map is shown because the 3D map isn't ready.
    bool IsFlat();

    // True while the player writes a text on the map: no key means "back" then, not even Backspace.
    bool TakesAllKeys();

    // The key or button for "back" was pressed. Returns true if the map has used it itself, to leave a list of its
    // index. Otherwise it is the menu's turn to close the map.
    bool GoBack();

    // The scene of the map, which the small map on the HUD shows too: there is only one in memory. Reads it if that hasn't
    // happened yet, which takes a moment. Null as long as its file isn't ready, or if it can't be used.
    const map::Scene* SharedScene();

    // Call both once per frame while the map is open, but not the first one when "back" was pressed.
    void HandleInput();
    void Draw();
}
