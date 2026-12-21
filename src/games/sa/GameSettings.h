// The game's own settings, as the settings screen shows them: tabs, sections and options.
//
// Every option reads and writes the same variable the stock menu does, applies the change the same
// way, and is saved to the game's settings file (gta_sa.set) with the game's own SaveSettings. The
// file stays the game's own: the stock menu shows the same values, and removing the mod keeps them.
// See docs/research/settings.md.

#pragma once

#include <span>
#include <string_view>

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

    struct Option
    {
        std::string_view label;
        std::string_view description;
        Kind kind = Kind::Toggle;
        std::span<const std::string_view> choices{};

        // The current value, and setting a new one: the variable plus whatever applies it.
        int (*get)() = nullptr;
        void (*set)(int value) = nullptr;
        // Puts back the game's default value.
        void (*restore)() = nullptr;

        // Shown under the description, for options with a catch (applies after a restart, say).
        std::string_view note{};
        // When it returns false the option is shown dimmed and can't be changed. nullptr: always available.
        bool (*available)() = nullptr;
    };

    struct Section
    {
        std::string_view title;
        std::span<const Option> options;
    };

    struct Tab
    {
        std::string_view title;
        std::span<const Section> sections;
    };

    std::span<const Tab> Tabs();

    bool IsAvailable(const Option& option);

    // Number of values a Toggle or Choice option has.
    int ValueCount(const Option& option);

    // Sets a new value: wraps around for toggles and choices, stops at the ends for sliders.
    // The settings file is saved shortly after the last change.
    void Change(const Option& option, int value);

    // Puts back the game's defaults of one tab, or of every tab.
    void Restore(const Tab& tab);
    void RestoreAll();

    // Saves the settings file once changes have stopped for a moment, so holding an arrow key on a
    // slider doesn't write the file ten times a second. Call every frame.
    void SaveWhenIdle();

    // Saves now if anything changed. Call when the settings screen closes.
    void SaveIfChanged();
}
