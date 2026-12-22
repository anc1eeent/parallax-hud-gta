// Keyboard input for the mod's own screens.
//
// The keyboard is read once per frame by Update(), and every screen asks the same snapshot, so a key
// press is seen identically by all of them and no screen keeps its own "was down" state.
//
// Keys are only read while the game's window is in front. Windows reports the keyboard to every
// program, so without this check a key pressed in a browser or a chat would act in the game.
//
// Keys are Windows virtual-key codes: VK_RETURN, VK_LEFT, 'Q' and so on.

#pragma once

namespace parallax::input
{
    // Reads the keyboard. Call once per frame, before any screen handles its input.
    void Update();

    // True while the key is held down.
    bool IsDown(int key);

    // True on the frame the key went down.
    bool Pressed(int key);

    // True on the frame the key went down, then repeatedly while it is held, like typing in a text
    // field: for moving through lists and sliders by holding an arrow key.
    bool PressedOrRepeated(int key);

    // Forgets this frame's presses. A screen that opens or closes another screen calls it, so the
    // key that did it doesn't act again on the next screen in the same frame.
    void Consume();

    // True when the game's window is the one in front.
    bool WindowFocused();
}
