// The Load Game screen: all save slots on the left; the selected save's town, mission and time on the right.
//
// The screen shows the saves, moves the selection and deletes saves. Its host (StartScreen.cpp or PauseMenu.cpp) decides when it is
// drawn and does the loading. While it is open over the start screen, the panorama behind it moves between towns to take the
// saves' pictures (see SavePictures.h).

#pragma once

#include <optional>

#include "core/render/Painter.h"

namespace parallax::sa::load_screen
{
    // Loads the mission summaries. Call once, after the game version check.
    void Install();

    // What the screen was opened from. In the pause menu there is progress to lose, so it asks before loading.
    // Before deleting it always asks.
    enum class Host
    {
        StartScreen,
        PauseMenu,
    };

    // Looks for the saves again and starts from the top of the list, where the most recent one is.
    void Open(Host host);

    // Shows on the save in this slot that the game couldn't load it.
    void MarkDamaged(int slot);

    struct Action
    {
        enum class Kind
        {
            Back,
            Load,
        };

        Kind kind = Kind::Back;
        int slot = 0; // 1-8, for Load
    };

    // What was pressed in this frame, on the keyboard or on the gamepad.
    struct Keys
    {
        bool up = false;
        bool down = false;
        bool accept = false;
        bool remove = false; // delete the selected save
        bool back = false;
    };

    // Call once per frame while the screen is open. Returns what the player asked for, if anything.
    std::optional<Action> HandleInput(const Keys& keys);

    void Draw(render::Painter& painter, float opacity);
}
