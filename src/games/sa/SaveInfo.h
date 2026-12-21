// What a GTA SA save file says about the moment it was saved: where, at what time, in what weather.
//
// Only the first block of the file is read, so this is quick and never touches the running game.

#pragma once

#include <CVector.h>

#include <filesystem>
#include <optional>
#include <string>

namespace parallax::sa::save
{
    struct Info
    {
        std::string name;        // the save's title, usually the last mission passed
        CVector cameraPosition;  // where the camera was, right next to the player
        bool inInterior = false; // saved inside a building, such as a safehouse
        int hour = 0;
        int minute = 0;
        short weather = 0; // eWeatherType
    };

    // Reads a save file (GTASAsf1.b ... GTASAsf8.b). Returns nothing if the file is missing or doesn't
    // look like a GTA SA save.
    std::optional<Info> Read(const std::filesystem::path& file);
}
