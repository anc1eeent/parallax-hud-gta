// Panorama scenes: where the start screen's camera looks, at what time and in what weather.
//
// Scenes are data, not code. They live in scenes.json next to the mod (the format is described in
// docs/scenes.md), so new scenes need no rebuild. If the file is missing or broken, a built-in scene
// keeps the start screen working.

#pragma once

#include <CVector.h>

#include <optional>
#include <span>
#include <string>
#include <vector>

#include "games/sa/SaveInfo.h"

namespace parallax::sa::scenes
{
    enum class City
    {
        LosSantos,
        SanFierro,
        LasVenturas,
        Countryside, // everything outside the three cities, desert included
    };

    // A camera shot: where the camera is and what it looks at.
    struct Shot
    {
        CVector position;
        CVector lookAt;
    };

    struct Scene
    {
        std::string id;
        City city = City::LosSantos;

        // Where the hidden player waits. The game loads collision, buildings, traffic and pedestrians
        // around the player, so this has to be near the shots.
        CVector player;

        // The hours the scene can be shown at when it isn't following a save. The range may wrap past
        // midnight: 21 to 4 is a night scene.
        int firstHour = 0;
        int lastHour = 23;

        // The weather to pick from when the scene isn't following a save (eWeatherType values).
        std::vector<short> weathers;

        // One shot per start screen page.
        Shot main;
        Shot story;
    };

    // A scene with the time and weather to show it at.
    struct Setup
    {
        Scene scene;
        int hour = 12;
        int minute = 0;
        short weather = 0;
    };

    // Loads the scenes file. Call once, after the game version check.
    void Install();

    // Reads the scenes file again; on errors the scenes already loaded stay. Returns true on success.
    bool Reload();

    // The loaded scenes; never empty.
    const std::vector<Scene>& All();

    // The town a position belongs to.
    City CityAt(const CVector& position);

    // The town a save was made in.
    City CityOf(const save::Info& save);

    // Short names used in the scenes file: "ls", "sf", "lv", "country"; and the game's weather names.
    const char* CityName(City city);
    const char* WeatherName(short weather);

    // Picks the scene for this start.
    // With a save: a scene in the save's town that fits the save's time, shown at the save's time and
    // weather, so the world looks the way the player left it.
    // Without a save: a random scene at a random time and weather it allows.
    // Either way, not the same scene as last time when there is a choice.
    Setup Choose(const std::optional<save::Info>& save);

    // A scene in the save's town, shown at the save's time and weather. Prefers scenes that fit the time and
    // aren't in `used`. Nothing if there is no scene in that town.
    std::optional<Setup> ForSave(const save::Info& save, std::span<const std::string> used);

    // A scene at a random time and weather it allows; for previewing scenes.
    Setup Random(const Scene& scene);
}
