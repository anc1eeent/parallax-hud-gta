// What the mod says in Ukrainian, Russian, Portuguese and Turkish in place of the game: names of places and missions, the
// statistics, and the summaries of the missions. The texts are in assets/translations, by the keys that the game has for them.

#pragma once

#include <string>
#include <unordered_map>

#include "games/sa/Localization.h"

namespace parallax::sa::translations
{
    struct Mission
    {
        std::string name;
        std::string summary;
    };

    struct Translation
    {
        std::unordered_map<std::string, std::string> names;
        std::unordered_map<std::string, Mission> missions;
    };

    // Reads the file of the language when it is needed for the first time. nullptr for the game's own languages, and
    // if the file is missing or damaged.
    const Translation* For(localization::Language language);
}
