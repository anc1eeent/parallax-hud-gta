// The marks that scripts put on the radar with CLEO+. The game doesn't know them: CLEO+ keeps a list of its own and
// draws it over the radar. More Radar Icons shows its shops this way, for example.

#pragma once

#include <optional>
#include <string>
#include <vector>

#include "core/render/Color.h"

struct RwTexture;

namespace parallax::sa::cleo_blips
{
    struct Mark
    {
        float x = 0.0f;
        float y = 0.0f;
        std::optional<float> z; // only marks on someone or something have a height
        int sprite = 0;         // eRadarSprite; 0 for a mark with a picture of its own
        RwTexture* texture = nullptr; // belongs to the script, and stays while the game stands still
        std::string textureName;      // in small letters
        render::Color color;
        bool shortRange = false; // of a shop and the like, which the player has to discover first
    };

    // Nothing without CLEO+, or with a version of it that keeps its marks in another way. The log says which it is.
    std::vector<Mark> Read();
}
