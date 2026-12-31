// The Load Game screen: all save slots on the left, with the autosave if there is one; the selected save's town, mission
// and time on the right. In a safehouse the same screen is the Save Game screen.
//
// The screen shows the saves, moves the selection, asks the questions and deletes saves. Its host (StartScreen.cpp or
// PauseMenu.cpp) decides when it is drawn and does the loading and saving. While it is open over the start screen, the
// panorama behind it moves between towns to take the saves' pictures (see SavePictures.h).

#pragma once

#include <optional>
#include <string>

#include "core/render/Painter.h"
#include "games/sa/StartupLoad.h"

namespace parallax::sa::load_screen
{
    // Loads the mission summaries. Call once, after the game version check.
    void Install();

    // What the screen was opened from. In the pause menu there is progress to lose, so it asks before loading.
    // Before deleting and overwriting it always asks. At a save point the screen saves instead of loading.
    enum class Host
    {
        StartScreen,
        PauseMenu,
        SavePoint,
    };

    // Looks for the saves again and starts from the top of the list, where the most recent one is.
    void Open(Host host);

    // Shows on the save in this slot that the game couldn't load it.
    void MarkDamaged(int slot);

    // What became of a Save. A new save is at the top of the list then, and only Continue is left to do; after a
    // failure the player can try another slot.
    void ShowSaved(bool saved);

    struct Action
    {
        enum class Kind
        {
            Back,
            Load,
            Save,
        };

        Kind kind = Kind::Back;
        int slot = 0; // for Load and Save, see startup::SaveSlot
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

    // How a save is called: "Tagging Up Turf", or "Save 3" when the file doesn't tell.
    std::string Name(const startup::SaveSlot& save);

    // "Los Santos  ·  12:07"
    std::string PlaceAndTime(const save::Info& info);
}
