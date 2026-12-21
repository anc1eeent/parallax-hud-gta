#include "games/sa/Localization.h"

#include <plugin.h>
#include <CMenuManager.h>

namespace parallax::sa::localization
{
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
