// Makes the 3D map of San Andreas from the player's own copy of the game.
//
// The map is not a picture: it has every house, hill and road of the game as a simplified shape. Those shapes belong to
// the makers of the game, so the mod can't bring them along. It makes them here, on the player's computer.

#pragma once

#include <cstdint>
#include <filesystem>
#include <ostream>

#include "core/bake/Progress.h"
#include "core/bake/Workers.h"

namespace parallax::sa::baker
{
    // A number that changes when the map has to be made again: because the game's files are others, or because the mod
    // makes the map in another way now.
    std::uint64_t SourceOf(const std::filesystem::path& game);

    // Reads the game in this folder and writes the scene file. Throws files::FileError if the game's files can't be used,
    // bake::Stopped, or std::bad_alloc.
    void BakeMap(const std::filesystem::path& game, const bake::Workers& workers, bake::Progress& progress,
                 std::ostream& file);
}
