// The mod's own UI text in the languages of San Andreas, following the game's language setting.
//
// Every piece of text is written next to where it is used, in all languages at once:
//
//     constexpr Text kBack{"BACK", "RETOUR", "ZURÜCK", "INDIETRO", "ATRÁS"};
//     painter.DrawString(position, Tr(kBack), style);
//
// Key names on key caps (ENTER, BACKSPACE) stay in English in every language: they name the keys
// printed on the keyboard.

#pragma once

#include <string>
#include <string_view>

namespace parallax::sa::localization
{
    // The game's languages, in the order the game numbers them (eLanguage).
    enum class Language
    {
        English,
        French,
        German,
        Italian,
        Spanish,
    };

    struct Text
    {
        std::string_view english;
        std::string_view french;
        std::string_view german;
        std::string_view italian;
        std::string_view spanish;
    };

    // The same text in every language, for names such as "HUD" or a language's own name.
    constexpr Text Same(std::string_view text)
    {
        return {text, text, text, text, text};
    }

    // The language chosen in the game's settings.
    Language Current();

    // The text in the current language; English where a translation is missing.
    std::string_view Tr(const Text& text);

    // Text of the game itself, such as the name of a district, in UTF-8.
    std::string FromGame(std::string_view text);

    // Capital letters, including accented ones (é -> É). Text is UTF-8.
    std::string Upper(std::string_view text);
}
