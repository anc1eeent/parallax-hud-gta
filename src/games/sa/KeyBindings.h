// The keys and mouse buttons of the game's actions: which action has which key in which situation, changing
// them, and ready-made schemes.
//
// The bindings are the game's own (CControllerConfigManager): the mod writes the same table the stock page
// does, and the game saves it with its settings. Gamepad buttons are left alone.
// See docs/research/settings.md.

#pragma once

#include <array>
#include <optional>
#include <span>
#include <string>

#include "games/sa/Localization.h"

namespace parallax::sa::key_bindings
{
    // A key or a mouse button, by the game's number for it (RsKeyCodes).
    struct Input
    {
        bool mouse = false;
        int code = 0;

        bool operator==(const Input&) const = default;
    };

    // Every action has room for two keys and one mouse button.
    inline constexpr int kPlaceCount = 3;

    // The inputs of an action, keys first; at most kPlaceCount.
    struct Inputs
    {
        std::array<Input, kPlaceCount> list{};
        int count = 0;

        const Input* begin() const
        {
            return list.data();
        }
        const Input* end() const
        {
            return list.data() + count;
        }
    };

    // One line of a situation: what an action does there. The same action can be on several lines: the key
    // that jumps on foot also climbs out of the water.
    struct Line
    {
        localization::Text label;
        int action = 0; // e_ControllerAction
    };

    enum class Group
    {
        Movement,
        Actions,
        Combat,
        Radio,
    };

    struct Block
    {
        Group group = Group::Movement;
        localization::Text title;
        std::span<const Line> lines;
        int column = 0; // 0 to 2
    };

    // A situation the player can be in, such as on foot or in an aircraft.
    struct Situation
    {
        localization::Text name;
        std::span<const Block> blocks;
    };

    // Loads the player's own scheme, if there is one. Call once, after the game version check.
    void Install();

    std::span<const Situation> Situations();

    Inputs InputsOf(int action);

    // True if an action of the situation has neither a key nor a mouse button.
    bool HasUnsetAction(const Situation& situation);

    // Gives an action an input, in place of `replaced` or in addition to the ones it has. The input is taken
    // from every other action that is active at the same time. Returns the labels of the visible actions that
    // lost it, separated by commas.
    std::string Assign(int action, const std::optional<Input>& replaced, const Input& input);

    // Takes an input away from an action.
    void Clear(int action, const Input& input);

    // --- Schemes ---------------------------------------------------------------------------------------

    // The ready-made schemes, and after them the player's own once a key has been changed.
    int SchemeCount();
    std::string SchemeName(int scheme);
    int CurrentScheme();
    void ApplyScheme(int scheme);

    // --- Waiting for a key -----------------------------------------------------------------------------

    enum class Capture
    {
        Waiting,
        Taken,
        Cancelled, // Esc
        Refused,   // a key the game keeps for itself
    };

    // Starts waiting. Keys that are already down don't count until they have been let go.
    void StartCapture();

    // Call every frame while waiting. `input` is set when the result is Taken.
    Capture UpdateCapture(Input& input);

    // True while any key or mouse button is down, by the game's own reading.
    bool AnythingDown();
}
