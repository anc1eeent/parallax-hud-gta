// What the keys and buttons mean in the mod's menus. Every screen asks here, so the same key does the same thing
// everywhere, and a gamepad works wherever the keyboard does.
//
//                    Keyboard            Gamepad (Xbox)              PlayStation
//   Choose           arrows              D-pad, left stick           the same
//   Accept           Enter               A                           Cross
//   Back             Backspace, Esc      B                           Circle
//   Remove           Del                 X                           Square
//   Extra            R                   Y                           Triangle
//   Tabs             Q, E                LB, RB                      L1, R1
//
// A gamepad of the Xbox kind is read from Windows; any other one through the game, which finds it with DirectInput or
// gets it from GInput.

#pragma once

#include "core/Gamepad.h"

namespace parallax::sa::menu_keys
{
    // Reads the keyboard and the gamepad. Call once per frame, at its start: before the game reads its own keys, so a
    // press reaches the game's menus and the mod's screens in the same frame.
    void Update();

    // On the frame of the press, and again and again while it is held.
    bool Up();
    bool Down();
    bool Left();
    bool Right();

    // Only on the frame of the press.
    bool Accept();
    bool Back();
    bool Remove();
    bool Extra();
    bool PreviousTab();
    bool NextTab();
    // Start: opens and closes the pause menu.
    bool Pause();
    // The game itself has just got Start from GInput. That can be a gamepad the mod doesn't see.
    bool PauseInGame();

    // Scrolls a long page: the wheel, Page Up and Page Down, and the right stick. How far it goes in this frame, in
    // notches of the wheel, above zero towards the end of the page.
    float Scroll();

    // --- What the prompts show ---------------------------------------------------------------------------

    // The player uses the gamepad at the moment: it was the last thing that was touched.
    bool ByGamepad();
    // The mouse has moved: the prompts name keys again.
    void UseKeyboard();

    // What the game gets the gamepad from.
    enum class Kind
    {
        None,
        XInput, // Windows shows it as an Xbox one, and the game reads it as a joystick
        Sony,   // a joystick of the game, made by Sony
        Other,  // any other joystick
        GInput, // that mod reads the gamepad for the game and brings back the buttons of the PlayStation 2
    };
    Kind GamepadKind();

    enum class Style
    {
        Xbox,
        PlayStation,
    };
    // Which buttons the gamepad has, by the setting Button Icons or by what is known about the gamepad.
    Style ButtonStyle();
}
