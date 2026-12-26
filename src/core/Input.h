// Keyboard input for the mod's own screens, and the mouse wheel.
//
// The keyboard is read once per frame by Update(), and every screen asks the same snapshot, so a key
// press is seen identically by all of them and no screen keeps its own "was down" state.
//
// Keys are only read while the game's window is in front. Windows reports the keyboard to every
// program, so without this check a key pressed in a browser or a chat would act in the game.
//
// Keys are Windows virtual-key codes: VK_RETURN, VK_LEFT, 'Q' and so on. The mouse buttons are keys
// too: VK_LBUTTON, VK_RBUTTON.

#pragma once

namespace parallax::input
{
    // Reads the keyboard. Call once per frame, at its start: before the game reads its own keyboard state,
    // so a key press reaches the game's menus and the mod's screens in the same frame.
    void Update();

    // True while the key is held down.
    bool IsDown(int key);

    // True on the frame the key went down.
    bool Pressed(int key);

    // True on the frame the key went down, then repeatedly while it is held, like typing in a text
    // field: for moving through lists and sliders by holding an arrow key.
    bool PressedOrRepeated(int key);

    // True on the frame the key was let go. For mouse clicks, which count when the button comes up.
    bool Released(int key);

    // How far the mouse wheel has turned since the last frame, in notches: above zero away from the player. Smooth
    // wheels and touchpads turn by parts of a notch.
    float Wheel();

    // Forgets this frame's presses and the wheel. A screen that opens or closes another screen calls it, so the
    // key that did it doesn't act again on the next screen in the same frame.
    void Consume();

    // True when the game's window is the one in front.
    bool WindowFocused();
}
