// Gets the scene file of the 3D map ready while the player is somewhere else.
//
// The mod can't bring the map along, because it consists of the shapes of the game. So the mod makes it from the player's
// own copy, once, in the background: while the start screen is open, and on during the game if there is no time to wait.
// Until then the map screen shows the flat map of the game's radar. The file is made again when the files of the game or
// the way to make it change.

#pragma once

#include <filesystem>
#include <memory>
#include <optional>

#include "core/map/FlatPicture.h"
#include "games/sa/Localization.h"

namespace parallax::sa::map_baking
{
    void Install();

    // The finished file. Nothing as long as there is none.
    std::optional<std::filesystem::path> SceneFile();

    // From 0 to 1 while the file is being made.
    std::optional<float> Progress();

    // The map for the time until then. It is given away once, because it takes 8 MB. Nothing if it was given away already,
    // isn't needed or can't be made. Right after the start of the game this may wait for a moment.
    std::unique_ptr<map::FlatPicture> TakeFlatMap();

    // Why there will be no file, at least not before the next start of the game.
    enum class Failure
    {
        None,
        Memory,   // the game has too little of it left
        TooOften, // the game ended several times while the file was being made
        Other,    // the log knows more
    };
    Failure WhyNot();

    // What the player reads beside the progress.
    inline constexpr localization::Text kLabel{"Preparing the map", "Préparation de la carte", "Karte wird vorbereitet",
                                               "Preparazione della mappa", "Preparando el mapa", "Карта готується",
                                               "Карта готовится", "Preparando o mapa", "Harita hazırlanıyor"};
}
