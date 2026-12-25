#include "games/sa/Localization.h"

#include <plugin.h>
#include <CMenuManager.h>

#include <array>

namespace parallax::sa::localization
{
    namespace
    {
        // The game's fonts number accented letters in their own way, from 0x80. The same letters in UTF-8.
        constexpr std::array kGameLetters{
            "À", "Á", "Â", "Ä", "Æ", "Ç", "È", "É", "Ê", "Ë", "Ì", "Í", "Î", "Ï", "Ò", "Ó",
            "Ô", "Ö", "Ù", "Ú", "Û", "Ü", "ß", "à", "á", "â", "ä", "æ", "ç", "è", "é", "ê",
            "ë", "ì", "í", "î", "ï", "ò", "ó", "ô", "ö", "ù", "ú", "û", "ü", "Ñ", "ñ", "¿",
        };
        constexpr unsigned char kFirstGameLetter = 0x80;
    }

    Language Current()
    {
        const int language = FrontEndMenuManager.m_nPrefsLanguage;
        if (language < static_cast<int>(Language::English) || language > static_cast<int>(Language::Spanish))
        {
            return Language::English;
        }
        return static_cast<Language>(language);
    }

    std::string_view Tr(const Text& text)
    {
        std::string_view translated;
        switch (Current())
        {
        case Language::English:
            break;
        case Language::French:
            translated = text.french;
            break;
        case Language::German:
            translated = text.german;
            break;
        case Language::Italian:
            translated = text.italian;
            break;
        case Language::Spanish:
            translated = text.spanish;
            break;
        }
        return translated.empty() ? text.english : translated;
    }

    std::string FromGame(std::string_view text)
    {
        std::string result;
        result.reserve(text.size());
        for (const char letter : text)
        {
            const auto code = static_cast<unsigned char>(letter);
            if (code >= ' ' && code < 0x7F)
            {
                result += letter;
            }
            else if (code >= kFirstGameLetter && code < kFirstGameLetter + kGameLetters.size())
            {
                result += kGameLetters[code - kFirstGameLetter];
            }
            else
            {
                result += '?';
            }
        }
        return result;
    }

    std::string Upper(std::string_view text)
    {
        std::string result;
        result.reserve(text.size());
        for (std::size_t i = 0; i < text.size(); ++i)
        {
            const auto byte = static_cast<unsigned char>(text[i]);
            if (byte >= 'a' && byte <= 'z')
            {
                result += static_cast<char>(byte - 'a' + 'A');
                continue;
            }
            // Accented Latin-1 letters are two bytes in UTF-8, C3 followed by A0..BE for à..þ.
            // Their capitals are 0x20 lower (C3 80..9E), except ÷ (C3 B7), which is not a letter.
            // ß and ÿ have no capital in Latin-1 and stay as they are.
            if (byte == 0xC3 && i + 1 < text.size())
            {
                const auto next = static_cast<unsigned char>(text[i + 1]);
                result += static_cast<char>(byte);
                result += static_cast<char>(next >= 0xA0 && next <= 0xBE && next != 0xB7 ? next - 0x20 : next);
                ++i;
                continue;
            }
            result += static_cast<char>(byte);
        }
        return result;
    }
}
