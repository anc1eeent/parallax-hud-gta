#include "games/sa/Scenes.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <random>
#include <sstream>

#include "core/Log.h"
#include "core/Module.h"

namespace parallax::sa::scenes
{
    namespace
    {
        using nlohmann::json;

        // The towns' outlines, as the game's own map zones draw them (x and y in metres).
        struct Bounds
        {
            float minX;
            float minY;
            float maxX;
            float maxY;

            bool Contains(const CVector& p) const
            {
                return p.x >= minX && p.x <= maxX && p.y >= minY && p.y <= maxY;
            }
        };

        constexpr Bounds kLosSantos{44.6f, -2892.97f, 2997.06f, -768.03f};
        constexpr Bounds kSanFierro{-2997.47f, -1115.58f, -1213.91f, 1659.68f};
        constexpr Bounds kLasVenturas{869.46f, 596.35f, 2997.06f, 2993.87f};

        // eWeatherType, in order.
        constexpr std::array<const char*, 23> kWeatherNames{
            "extrasunny_la",
            "sunny_la",
            "extrasunny_smog_la",
            "sunny_smog_la",
            "cloudy_la",
            "sunny_sf",
            "extrasunny_sf",
            "cloudy_sf",
            "rainy_sf",
            "foggy_sf",
            "sunny_vegas",
            "extrasunny_vegas",
            "cloudy_vegas",
            "extrasunny_countryside",
            "sunny_countryside",
            "cloudy_countryside",
            "rainy_countryside",
            "extrasunny_desert",
            "sunny_desert",
            "sandstorm_desert",
            "underwater",
            "extracolours_1",
            "extracolours_2",
        };

        // The last weather that can be seen outdoors; after it come the underwater and special tints.
        constexpr short kLastOutdoorWeather = 19;

        constexpr std::array<std::pair<const char*, City>, 4> kCityNames{{
            {"ls", City::LosSantos},
            {"sf", City::SanFierro},
            {"lv", City::LasVenturas},
            {"country", City::Countryside},
        }};

        // Weather for scenes that don't list their own: the town's usual weather.
        std::vector<short> DefaultWeathers(City city)
        {
            switch (city)
            {
            case City::LosSantos:
                return {0, 1, 2, 3, 4};
            case City::SanFierro:
                return {5, 6, 7, 8, 9};
            case City::LasVenturas:
                return {10, 11, 12};
            case City::Countryside:
                return {13, 14, 15, 16};
            }
            return {1};
        }

        // Used when the scenes file is missing or has no valid scene: Downtown Los Santos at golden hour.
        Scene BuiltInScene()
        {
            Scene scene;
            scene.id = "built-in";
            scene.city = City::LosSantos;
            scene.player = {1550.0f, -1320.0f, 300.0f};
            scene.firstHour = 19;
            scene.lastHour = 19;
            scene.weathers = {1};
            scene.main = {{1900.0f, -1700.0f, 75.0f}, {1550.0f, -1320.0f, 60.0f}};
            scene.story = {{1300.0f, -1520.0f, 95.0f}, {1560.0f, -1300.0f, 70.0f}};
            return scene;
        }

        std::vector<Scene>& Loaded()
        {
            static std::vector<Scene> scenes{BuiltInScene()};
            return scenes;
        }

        std::mt19937& Generator()
        {
            static std::mt19937 generator{std::random_device{}()};
            return generator;
        }

        int RandomInt(int min, int max)
        {
            return std::uniform_int_distribution<int>(min, max)(Generator());
        }

        // Debug builds read the repository's copy of the file, so edits show up with F6 without a rebuild.
        // Release builds read the copy next to the mod.
        std::filesystem::path ScenesFile()
        {
#if defined(PARALLAX_DEV_ASSETS)
            const std::filesystem::path repository = std::filesystem::path(PARALLAX_DEV_ASSETS) / "scenes.json";
            if (std::filesystem::exists(repository))
            {
                return repository;
            }
#endif
            return AssetDirectory() / "scenes.json";
        }

        // Remembers the last scene shown, so the next start can pick another one.
        std::filesystem::path StateFile()
        {
            return AssetDirectory() / "state.json";
        }

        std::string LastSceneId()
        {
            std::ifstream file(StateFile());
            if (!file)
            {
                return {};
            }
            const json state = json::parse(file, nullptr, false);
            if (state.is_object() && state.contains("lastScene") && state["lastScene"].is_string())
            {
                return state["lastScene"].get<std::string>();
            }
            return {};
        }

        void RememberScene(const std::string& id)
        {
            std::ofstream file(StateFile(), std::ios::trunc);
            file << json{{"lastScene", id}}.dump(2) << '\n';
        }

        // --- Reading the file -------------------------------------------------------------------

        std::optional<CVector> ReadVector(const json& value)
        {
            if (!value.is_array() || value.size() != 3)
            {
                return std::nullopt;
            }
            for (const json& component : value)
            {
                if (!component.is_number())
                {
                    return std::nullopt;
                }
            }
            return CVector(value[0].get<float>(), value[1].get<float>(), value[2].get<float>());
        }

        std::optional<Shot> ReadShot(const json& value)
        {
            if (!value.is_object() || !value.contains("position") || !value.contains("lookAt"))
            {
                return std::nullopt;
            }
            const std::optional<CVector> position = ReadVector(value["position"]);
            const std::optional<CVector> lookAt = ReadVector(value["lookAt"]);
            if (!position || !lookAt)
            {
                return std::nullopt;
            }
            return Shot{*position, *lookAt};
        }

        std::optional<short> WeatherFromName(const std::string& name)
        {
            for (std::size_t i = 0; i < kWeatherNames.size(); ++i)
            {
                if (name == kWeatherNames[i])
                {
                    return static_cast<short>(i);
                }
            }
            return std::nullopt;
        }

        // One scene from the file. Returns nothing, and writes the reason to the log, if it is incomplete.
        std::optional<Scene> ReadScene(const json& value, std::size_t number)
        {
            Scene scene;
            if (value.is_object() && value.contains("id") && value["id"].is_string())
            {
                scene.id = value["id"].get<std::string>();
            }
            const auto skip = [&](std::string_view reason) {
                log::Warning("scenes.json: scene {} ({}) skipped: {}", number, scene.id.empty() ? "no id" : scene.id,
                             reason);
                return std::nullopt;
            };
            if (scene.id.empty())
            {
                return skip("it needs an \"id\"");
            }

            const auto city = value.contains("city") && value["city"].is_string()
                                  ? std::ranges::find(kCityNames, value["city"].get<std::string>(),
                                                      [](const auto& entry) { return std::string(entry.first); })
                                  : kCityNames.end();
            if (city == kCityNames.end())
            {
                return skip("\"city\" must be \"ls\", \"sf\", \"lv\" or \"country\"");
            }
            scene.city = city->second;

            const std::optional<CVector> player = value.contains("player") ? ReadVector(value["player"]) : std::nullopt;
            if (!player)
            {
                return skip("\"player\" must be [x, y, z]");
            }
            scene.player = *player;

            const json views = value.contains("views") ? value["views"] : json();
            const std::optional<Shot> main = views.contains("main") ? ReadShot(views["main"]) : std::nullopt;
            const std::optional<Shot> story = views.contains("story") ? ReadShot(views["story"]) : std::nullopt;
            if (!main || !story)
            {
                return skip("\"views\" needs \"main\" and \"story\", each with \"position\" and \"lookAt\"");
            }
            scene.main = *main;
            scene.story = *story;

            if (value.contains("hours"))
            {
                const json& hours = value["hours"];
                if (!hours.is_array() || hours.size() != 2 || !hours[0].is_number_integer() ||
                    !hours[1].is_number_integer() || hours[0].get<int>() < 0 || hours[0].get<int>() > 23 ||
                    hours[1].get<int>() < 0 || hours[1].get<int>() > 23)
                {
                    return skip("\"hours\" must be [first, last], each 0 to 23");
                }
                scene.firstHour = hours[0].get<int>();
                scene.lastHour = hours[1].get<int>();
            }

            if (value.contains("weather") && value["weather"].is_array())
            {
                for (const json& name : value["weather"])
                {
                    const std::optional<short> weather =
                        name.is_string() ? WeatherFromName(name.get<std::string>()) : std::nullopt;
                    if (weather)
                    {
                        scene.weathers.push_back(*weather);
                    }
                    else
                    {
                        log::Warning("scenes.json: scene {} ({}): unknown weather {}", number, scene.id, name.dump());
                    }
                }
            }
            if (scene.weathers.empty())
            {
                scene.weathers = DefaultWeathers(scene.city);
            }
            return scene;
        }

        // Reads the whole file. Returns nothing if it can't be used at all.
        std::optional<std::vector<Scene>> ReadFile(const std::filesystem::path& path)
        {
            std::ifstream file(path);
            if (!file)
            {
                log::Warning("Scenes file not found: {}", log::ToUtf8(path));
                return std::nullopt;
            }

            json root;
            try
            {
                // Comments are allowed, so the file can explain itself.
                root = json::parse(file, nullptr, true, true);
            }
            catch (const json::parse_error& error)
            {
                log::Error("scenes.json is not valid JSON: {}", error.what());
                return std::nullopt;
            }

            if (!root.is_object() || !root.contains("scenes") || !root["scenes"].is_array())
            {
                log::Error("scenes.json must be an object with a \"scenes\" list");
                return std::nullopt;
            }

            std::vector<Scene> scenes;
            std::size_t number = 0;
            for (const json& value : root["scenes"])
            {
                if (std::optional<Scene> scene = ReadScene(value, ++number))
                {
                    scenes.push_back(std::move(*scene));
                }
            }
            if (scenes.empty())
            {
                log::Error("scenes.json has no valid scene");
                return std::nullopt;
            }
            log::Info("Loaded {} scenes from {}", scenes.size(), log::ToUtf8(path));
            return scenes;
        }

        // --- Choosing ---------------------------------------------------------------------------

        bool AllowsHour(const Scene& scene, int hour)
        {
            if (scene.firstHour <= scene.lastHour)
            {
                return hour >= scene.firstHour && hour <= scene.lastHour;
            }
            return hour >= scene.firstHour || hour <= scene.lastHour; // wraps past midnight
        }

        int RandomHour(const Scene& scene)
        {
            const int span = (scene.lastHour - scene.firstHour + 24) % 24;
            return (scene.firstHour + RandomInt(0, span)) % 24;
        }

        short RandomWeather(const Scene& scene)
        {
            return scene.weathers[RandomInt(0, static_cast<int>(scene.weathers.size()) - 1)];
        }

        // Narrows the candidates to those that pass `keep`, unless none would be left.
        template <class Predicate>
        void Prefer(std::vector<const Scene*>& candidates, Predicate keep)
        {
            std::vector<const Scene*> kept;
            std::ranges::copy_if(candidates, std::back_inserter(kept), [&](const Scene* scene) { return keep(*scene); });
            if (!kept.empty())
            {
                candidates = std::move(kept);
            }
        }

        const Scene& PickOne(const std::vector<const Scene*>& candidates)
        {
            return *candidates[RandomInt(0, static_cast<int>(candidates.size()) - 1)];
        }

        // The scene the way the player left the world.
        Setup AtSaveTime(const Scene& scene, const save::Info& save)
        {
            Setup setup = Random(scene);
            setup.hour = save.hour;
            setup.minute = save.minute;
            // The save's weather fits only its own town; underwater and special tints never fit a panorama.
            if (scene.city == CityOf(save) && save.weather <= kLastOutdoorWeather)
            {
                setup.weather = save.weather;
            }
            return setup;
        }
    }

    void Install()
    {
        Reload();
    }

    bool Reload()
    {
        std::optional<std::vector<Scene>> scenes = ReadFile(ScenesFile());
        if (!scenes)
        {
            log::Warning("Keeping the {} scene(s) already loaded", Loaded().size());
            return false;
        }
        Loaded() = std::move(*scenes);
        return true;
    }

    const std::vector<Scene>& All()
    {
        return Loaded();
    }

    City CityAt(const CVector& position)
    {
        if (kLosSantos.Contains(position))
        {
            return City::LosSantos;
        }
        if (kSanFierro.Contains(position))
        {
            return City::SanFierro;
        }
        if (kLasVenturas.Contains(position))
        {
            return City::LasVenturas;
        }
        return City::Countryside;
    }

    City CityOf(const save::Info& save)
    {
        if (!save.level)
        {
            return CityAt(save.cameraPosition);
        }
        // eLevelName
        switch (*save.level)
        {
        case 1:
            return City::LosSantos;
        case 2:
            return City::SanFierro;
        case 3:
            return City::LasVenturas;
        default:
            return City::Countryside;
        }
    }

    const char* CityName(City city)
    {
        for (const auto& [name, value] : kCityNames)
        {
            if (value == city)
            {
                return name;
            }
        }
        return "?";
    }

    const char* WeatherName(short weather)
    {
        return weather >= 0 && weather < static_cast<short>(kWeatherNames.size()) ? kWeatherNames[weather] : "?";
    }

    Setup Random(const Scene& scene)
    {
        return {scene, RandomHour(scene), RandomInt(0, 11) * 5, RandomWeather(scene)};
    }

    std::optional<Setup> ForSave(const save::Info& save, std::span<const std::string> used)
    {
        std::vector<const Scene*> candidates;
        for (const Scene& scene : All())
        {
            if (scene.city == CityOf(save))
            {
                candidates.push_back(&scene);
            }
        }
        if (candidates.empty())
        {
            return std::nullopt;
        }
        Prefer(candidates, [&](const Scene& scene) { return AllowsHour(scene, save.hour); });
        Prefer(candidates, [&](const Scene& scene) { return std::ranges::find(used, scene.id) == used.end(); });
        return AtSaveTime(PickOne(candidates), save);
    }

    Setup Choose(const std::optional<save::Info>& save)
    {
        std::vector<const Scene*> candidates;
        for (const Scene& scene : All())
        {
            candidates.push_back(&scene);
        }

        if (save)
        {
            Prefer(candidates, [&](const Scene& scene) { return scene.city == CityOf(*save); });
            Prefer(candidates, [&](const Scene& scene) { return AllowsHour(scene, save->hour); });
        }
        const std::string lastId = LastSceneId();
        Prefer(candidates, [&](const Scene& scene) { return scene.id != lastId; });

        const Scene& scene = PickOne(candidates);
        const Setup setup = save ? AtSaveTime(scene, *save) : Random(scene);

        RememberScene(scene.id);
        log::Info("Scene {} ({}), {:02}:{:02}, {}{}", scene.id, CityName(scene.city), setup.hour, setup.minute,
                  WeatherName(setup.weather), save ? ", following the save" : "");
        return setup;
    }
}
