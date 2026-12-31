// The letters in the texts of San Andreas, as UTF-8.
//
// The game stores one byte for a letter, and its fonts decide what the byte looks like. A fan translation replaces
// the texts together with the fonts, so the same byte is another letter there: 0x82 is "Â" in the game and "Г" in
// the Russian translation of SanLtd Team.
//
// Nothing here needs the game, so the tests cover it.

#pragma once

#include <string>
#include <string_view>

namespace parallax::sa::localization
{
    enum class Letters
    {
        Game,    // the five languages of the game
        SanLtd,  // the Russian translation of SanLtd Team, and what is built on it
        Turkish, // the Turkish translations, which put their letters in the place of accented ones
        Unknown, // some other translation
    };

    // Tells the letters of the loaded texts by the name of Los Santos in them. It is plain ASCII in all five languages
    // of the game.
    Letters RecognizeLetters(std::string_view losSantos);

    // A text of the game in UTF-8. Unknown letters are read as the game's own.
    std::string Decode(std::string_view text, Letters letters);

    enum class Alphabet
    {
        Any,
        Turkish, // i and ı are two letters: their capitals are İ and I
    };

    // Capital letters, including accented and Cyrillic ones (é -> É, ж -> Ж). Text is UTF-8.
    std::string Upper(std::string_view text, Alphabet alphabet = Alphabet::Any);
}
