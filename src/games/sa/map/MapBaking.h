// Gets the scene file of the 3D map ready while the player is somewhere else.
//
// The mod can't bring the map along, because it consists of the shapes of the game. So the mod makes it from the player's
// own copy, once, in the background: while the start screen is open, and on during the game if there is no time to wait.
// Until then the stock map opens. The file is made again when the files of the game or the way to make it change.

#pragma once

#include <filesystem>
#include <optional>

#include "games/sa/Localization.h"

namespace parallax::sa::map_baking
{
    void Install();

    // The finished file. Nothing as long as there is none.
    std::optional<std::filesystem::path> SceneFile();

    // From 0 to 1 while the file is being made.
    std::optional<float> Progress();

    // What the player reads beside the progress.
    inline constexpr localization::Text kLabel{"Preparing the map", "Préparation de la carte", "Karte wird vorbereitet",
                                               "Preparazione della mappa", "Preparando el mapa"};
}
