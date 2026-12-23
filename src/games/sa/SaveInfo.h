// What a GTA SA save file says about the moment it was saved: the last mission, where, at what time, in what
// weather. Only the file is read; the running game is never touched.

#pragma once

#include <CVector.h>

#include <filesystem>
#include <optional>
#include <string>

namespace parallax::sa::save
{
    // When a save was made, by the computer's clock.
    struct Date
    {
        int year = 0;
        int month = 0; // 1-12
        int day = 0;
        int hour = 0;
        int minute = 0;

        bool operator==(const Date&) const = default;
    };

    struct Info
    {
        std::string name;            // the save's title, usually the last mission passed; UTF-8
        std::optional<Date> date;    // nothing if the file holds no valid date
        std::optional<int> progress; // percent of the game completed; nothing if it can't be read

        // The town the player was last outdoors in (eLevelName: 0 countryside, 1 Los Santos, 2 San Fierro,
        // 3 Las Venturas). Better than the position, because the game keeps interiors in a place of their
        // own, away from the building they belong to. Nothing if it can't be read.
        std::optional<int> level;

        CVector cameraPosition;      // where the camera was, right next to the player
        bool inInterior = false;     // saved inside a building, such as a safehouse
        int hour = 0;
        int minute = 0;
        short weather = 0; // eWeatherType
    };

    // Reads a save file (GTASAsf1.b ... GTASAsf8.b). Returns nothing if the file is missing or doesn't
    // look like a GTA SA save.
    std::optional<Info> Read(const std::filesystem::path& file);
}
