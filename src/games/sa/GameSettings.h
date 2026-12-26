// The game's own settings, as the settings screen shows them: tabs, sections and options.
//
// Every option reads and writes the same variable the stock menu does, applies the change the same
// way, and is saved to the game's settings file (gta_sa.set) with the game's own SaveSettings. The
// file stays the game's own: the stock menu shows the same values, and removing the mod keeps them.
// The few options that only the mod has are kept in its own file: see ModSettings.h.
// See docs/research/settings.md.

#pragma once

#include <span>
#include <string>

#include "games/sa/Localization.h"

namespace parallax::sa::game_settings
{
    enum class Kind
    {
        Slider, // a value from 0 to kSliderSteps
        Toggle, // 0 = off, 1 = on
        Choice, // an index into `choices`
        Link,   // opens another page; has no value
    };

    // Sliders show 0 to 10: ten steps over the option's whole range.
    inline constexpr int kSliderSteps = 10;

    using localization::Text;

    struct Option
    {
        Text label;
        Text description;
        Kind kind = Kind::Toggle;
        std::span<const Text> choices{};

        // The current value, and setting a new one: the variable plus whatever applies it.
        int (*get)() = nullptr;
        void (*set)(int value) = nullptr;
        // Puts back the game's default value.
        void (*restore)() = nullptr;

        // Shown under the description, for options with a catch (applies after a restart, say).
        Text note{};
        // When it returns false the option is shown dimmed and can't be changed. nullptr: always available.
        bool (*available)() = nullptr;

        // For choices known only while the game runs, such as the screen's resolutions: how many there
        // are and what each is called. They replace `choices`.
        int (*count)() = nullptr;
        std::string (*choiceName)(int value) = nullptr;

        // For options that take effect only when the player confirms them: set() just picks a value,
        // apply() puts it to use and cancel() goes back to the one in use.
        bool (*pending)() = nullptr;
        void (*apply)() = nullptr;
        void (*cancel)() = nullptr;
    };

    struct Section
    {
        Text title;
        std::span<const Option> options;
    };

    struct Tab
    {
        Text title;
        std::span<const Section> sections;
        // The radio plays while this tab is shown, so its options can be heard.
        bool playsRadio = false;
        // This tab has a layout of its own, with the keyboard: see ControlsTab.h.
        bool showsKeys = false;
    };

    std::span<const Tab> Tabs();

    bool IsAvailable(const Option& option);

    // Number of values a Toggle or Choice option has.
    int ValueCount(const Option& option);

    // The name of a Choice option's value, in the current language.
    std::string ChoiceName(const Option& option, int value);

    // What to show for a Toggle's or a Choice's value: "On", "High".
    std::string ValueName(const Option& option, int value);

    // Tells that something was changed outside the options, such as a key: it is saved the same way.
    void MarkChanged();

    // Sets a new value: wraps around for toggles and choices, stops at the ends for sliders.
    // The settings file is saved shortly after the last change.
    void Change(const Option& option, int value);

    // For options with apply(): whether a value is picked but not in use yet, and what to do with it.
    bool IsPending(const Option& option);
    void Apply(const Option& option);
    void Cancel(const Option& option);

    // Puts back the game's defaults of one tab, or of every tab.
    void Restore(const Tab& tab);
    void RestoreAll();

    // Saves the settings file once changes have stopped for a moment, so holding an arrow key on a
    // slider doesn't write the file ten times a second. Call every frame.
    void SaveWhenIdle();

    // Saves now if anything changed. Call when the settings screen closes.
    void SaveIfChanged();
}
