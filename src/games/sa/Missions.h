// Short summaries of the story missions, for the Load Game screen. The texts are in assets/missions.json.

#pragma once

#include <string_view>

namespace parallax::sa::missions
{
    // Loads the texts. Call once, after the game version check.
    void Install();

    // What happens in a mission, by its English name as a save holds it; capitals and punctuation don't
    // matter. Empty for a name that isn't known, such as one in another language.
    std::string_view Summary(std::string_view name);
}
