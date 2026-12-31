#include "games/sa/Letters.h"

#include <algorithm>
#include <array>
#include <cstddef>

namespace parallax::sa::localization
{
    namespace
    {
        // All tables begin at this byte.
        constexpr unsigned char kFirst = 0x80;

        // The game's fonts number accented letters in their own way.
        constexpr std::array<std::string_view, 48> kGame{
            "À", "Á", "Â", "Ä", "Æ", "Ç", "È", "É", "Ê", "Ë", "Ì", "Í", "Î", "Ï", "Ò", "Ó",
            "Ô", "Ö", "Ù", "Ú", "Û", "Ü", "ß", "à", "á", "â", "ä", "æ", "ç", "è", "é", "ê",
            "ë", "ì", "í", "î", "ï", "ò", "ó", "ô", "ö", "ù", "ú", "û", "ü", "Ñ", "ñ", "¿",
        };

        // Turkish letters stand where the game has accented ones that Turkish doesn't need. Some letters have
        // two places, because the texts use both. Found by sdksahintr-lab.
        constexpr std::array<std::string_view, 48> kTurkish{
            "À", "Ş", "Â", "Ä", "Æ", "Ç", "È", "ş", "Ê", "Ë", "Ì", "İ", "Î", "İ", "Ò", "Ğ",
            "Ô", "Ö", "Ù", "Ú", "Û", "Ü", "ß", "à", "ş", "â", "ä", "æ", "ç", "è", "é", "ê",
            "ë", "ı", "ı", "i", "i", "ò", "ğ", "ô", "ö", "ù", "ú", "û", "ü", "Ñ", "ñ", "¿",
        };

        // Only the letters that no Latin one looks like have a place of their own. The texts never use Ъ (0x90); it is
        // where the order puts it.
        constexpr std::array<std::string_view, 48> kSanLtd{
            "Б", "Ф", "Г", "Д", "Ж", "И", "Й", "Л", "З", "Ц", "Щ", "В", "П", "Ч", "Ш", "Т",
            "Ъ", "Ы", "Ь", "Э", "Ю", "Я", "М", "б", "ф", "г", "д", "ж", "и", "й", "л", "з",
            "ц", "щ", "в", "п", "ч", "ш", "т", "ъ", "ы", "ь", "э", "ю", "я", "Н", "н", "м",
        };

        // The other letters of SanLtd Team are the Latin ones that look the same.
        constexpr std::string_view kLatin = "ACEKOPXYacekopxy";
        constexpr std::array<std::string_view, 16> kLooksTheSame{
            "А", "С", "Е", "К", "О", "Р", "Х", "У", "а", "с", "е", "к", "о", "р", "х", "у",
        };
        static_assert(kLatin.size() == kLooksTheSame.size());

        bool IsLatin(char letter)
        {
            return (letter >= 'A' && letter <= 'Z') || (letter >= 'a' && letter <= 'z');
        }

        bool IsExtra(char letter)
        {
            return static_cast<unsigned char>(letter) >= kFirst;
        }

        // Punctuation and digits as they are, the letters above ASCII from a table.
        void Append(std::string& result, char letter, const std::array<std::string_view, 48>& table)
        {
            const auto code = static_cast<unsigned char>(letter);
            if (code >= ' ' && code < 0x7F)
            {
                result += letter;
            }
            else if (code >= kFirst && code < kFirst + table.size())
            {
                result += table[code - kFirst];
            }
            else
            {
                result += '?';
            }
        }

        // A word is Russian if it has a letter that is only in Russian words, or none that is only in English ones.
        // "Kopo" of "Корона" has to become Cyrillic too: a Cyrillic к is lower than a Latin k.
        void AppendSanLtdWord(std::string& result, std::string_view word)
        {
            const bool russian = std::ranges::any_of(word, IsExtra) ||
                                 std::ranges::all_of(word, [](char letter) { return kLatin.contains(letter); });
            for (const char letter : word)
            {
                const std::size_t same = kLatin.find(letter);
                if (russian && same != std::string_view::npos)
                {
                    result += kLooksTheSame[same];
                }
                else
                {
                    Append(result, letter, kSanLtd);
                }
            }
        }

        // What the translation left in English: "Pay 'n' Spray". Such a text has no letter of the translation's own,
        // and one that looks like no Cyrillic letter.
        bool IsEnglish(std::string_view text)
        {
            return std::ranges::none_of(text, IsExtra) &&
                   std::ranges::any_of(text, [](char letter) { return IsLatin(letter) && !kLatin.contains(letter); });
        }

        std::string DecodeSanLtd(std::string_view text)
        {
            if (IsEnglish(text))
            {
                return std::string(text);
            }
            const auto inWord = [](char letter) { return IsLatin(letter) || IsExtra(letter); };
            std::string result;
            result.reserve(text.size() * 2);
            while (!text.empty())
            {
                const auto end = static_cast<std::size_t>(std::ranges::find_if_not(text, inWord) - text.begin());
                AppendSanLtdWord(result, text.substr(0, end));
                text.remove_prefix(end);
                if (!text.empty())
                {
                    Append(result, text.front(), kSanLtd);
                    text.remove_prefix(1);
                }
            }
            return result;
        }

        // Some of their texts have a few letters in the code page of Windows for Turkish (1254), above the table.
        std::string_view FromWindowsTurkish(char letter)
        {
            switch (static_cast<unsigned char>(letter))
            {
            case 0xC7: return "Ç";
            case 0xD0: return "Ğ";
            case 0xD6: return "Ö";
            case 0xDC: return "Ü";
            case 0xDD: return "İ";
            case 0xDE: return "Ş";
            case 0xE7: return "ç";
            case 0xF0: return "ğ";
            case 0xF6: return "ö";
            case 0xFC: return "ü";
            case 0xFD: return "ı";
            case 0xFE: return "ş";
            default: return {};
            }
        }

        std::string DecodeTurkish(std::string_view text)
        {
            std::string result;
            result.reserve(text.size() * 2);
            for (const char letter : text)
            {
                if (const std::string_view known = FromWindowsTurkish(letter); !known.empty())
                {
                    result += known;
                }
                else
                {
                    Append(result, letter, kTurkish);
                }
            }
            return result;
        }

        // The capital of a letter of two bytes in UTF-8, or the letter itself if it has none here.
        std::array<unsigned char, 2> Capital(unsigned char lead, unsigned char next)
        {
            const auto letter = [](int first, int second)
            {
                return std::array{static_cast<unsigned char>(first), static_cast<unsigned char>(second)};
            };
            switch (lead)
            {
            case 0xC3: // à..þ are 0x20 above À..Þ. ÷ is not a letter, and ß and ÿ have no capital in Latin-1.
                return next >= 0xA0 && next <= 0xBE && next != 0xB7 ? letter(lead, next - 0x20) : letter(lead, next);
            case 0xC4: // ğ
            case 0xC5: // ş
                return next == 0x9F ? letter(lead, 0x9E) : letter(lead, next);
            case 0xD0: // а..п
                return next >= 0xB0 ? letter(lead, next - 0x20) : letter(lead, next);
            case 0xD1: // р..я, then ѐ..џ with ё, є, і and ї
                return next < 0x90 ? letter(0xD0, next + 0x20) : next < 0xA0 ? letter(0xD0, next - 0x10) : letter(lead, next);
            case 0xD2: // ґ
                return next == 0x91 ? letter(lead, 0x90) : letter(lead, next);
            default:
                return letter(lead, next);
            }
        }
    }

    Letters RecognizeLetters(std::string_view losSantos)
    {
        if (std::ranges::none_of(losSantos, IsExtra))
        {
            return Letters::Game;
        }
        const std::string name = DecodeSanLtd(losSantos);
        return name.starts_with("Лос") && name.ends_with("Сантос") ? Letters::SanLtd : Letters::Unknown;
    }

    std::string Decode(std::string_view text, Letters letters)
    {
        if (letters == Letters::SanLtd)
        {
            return DecodeSanLtd(text);
        }
        if (letters == Letters::Turkish)
        {
            return DecodeTurkish(text);
        }
        std::string result;
        result.reserve(text.size());
        for (const char letter : text)
        {
            Append(result, letter, kGame);
        }
        return result;
    }

    std::string Upper(std::string_view text, Alphabet alphabet)
    {
        constexpr std::string_view kDotless = "ı"; // the only letter here whose capital is shorter than itself
        std::string result;
        result.reserve(text.size());
        for (std::size_t i = 0; i < text.size(); ++i)
        {
            const auto byte = static_cast<unsigned char>(text[i]);
            if (byte == 'i' && alphabet == Alphabet::Turkish)
            {
                result += "İ";
            }
            else if (text.substr(i).starts_with(kDotless))
            {
                result += 'I';
                ++i;
            }
            else if (byte >= 'a' && byte <= 'z')
            {
                result += static_cast<char>(byte - 'a' + 'A');
            }
            else if (byte >= 0xC0 && byte < 0xE0 && i + 1 < text.size())
            {
                const auto [lead, next] = Capital(byte, static_cast<unsigned char>(text[++i]));
                result += static_cast<char>(lead);
                result += static_cast<char>(next);
            }
            else
            {
                result += static_cast<char>(byte);
            }
        }
        return result;
    }
}
