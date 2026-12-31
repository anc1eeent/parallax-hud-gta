#include "games/sa/ModSettings.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <type_traits>

#include "core/Log.h"
#include "core/Module.h"
#include "core/SafeFile.h"

namespace parallax::sa::mod_settings
{
    namespace
    {
        using nlohmann::json;

        struct Settings
        {
            bool panorama = true;
            bool mapFog = true;
            bool mapTerritories = true;
            int mapHeight = 0;
            Menus menuLanguage = Menus::LikeGame;
            Buttons buttonIcons = Buttons::Automatic;
        };

        // How the file names the languages, in the order of Menus. The first one isn't written.
        constexpr std::array<std::string_view, 6> kLanguages{"", "en", "uk", "ru", "pt", "tr"};
        // The same for the gamepads, in the order of Buttons.
        constexpr std::array<std::string_view, 3> kButtons{"", "xbox", "playstation"};

        std::filesystem::path File()
        {
            return AssetDirectory() / "settings.json";
        }

        Settings Load()
        {
            Settings settings;
            std::ifstream file(File());
            if (!file)
            {
                return settings; // the player has never changed anything
            }
            const json root = json::parse(file, nullptr, false);
            if (!root.is_object())
            {
                log::Warning("settings.json is damaged: ignored");
                return settings;
            }
            const auto read = [&root](const char* name, bool& value)
            {
                if (const auto found = root.find(name); found != root.end() && found->is_boolean())
                {
                    value = found->get<bool>();
                }
            };
            read("panorama", settings.panorama);
            read("mapFog", settings.mapFog);
            read("mapTerritories", settings.mapTerritories);
            const auto readName = [&root](const char* name, const auto& names, auto& value)
            {
                if (const auto found = root.find(name); found != root.end() && found->is_string())
                {
                    if (const auto known = std::ranges::find(names, found->get<std::string>()); known != names.end())
                    {
                        value = static_cast<std::remove_reference_t<decltype(value)>>(known - names.begin());
                    }
                }
            };
            readName("menuLanguage", kLanguages, settings.menuLanguage);
            readName("buttonIcons", kButtons, settings.buttonIcons);
            if (const auto found = root.find("mapResolution"); found != root.end() && found->is_number_integer())
            {
                const auto known = std::ranges::find(kMapHeights, found->get<int>());
                if (known != kMapHeights.end())
                {
                    settings.mapHeight = *known;
                }
            }
            return settings;
        }

        json ToJson(const Settings& settings)
        {
            json root{{"panorama", settings.panorama},
                      {"mapFog", settings.mapFog},
                      {"mapTerritories", settings.mapTerritories}};
            if (settings.menuLanguage != Menus::LikeGame)
            {
                root["menuLanguage"] = kLanguages[static_cast<std::size_t>(settings.menuLanguage)];
            }
            if (settings.buttonIcons != Buttons::Automatic)
            {
                root["buttonIcons"] = kButtons[static_cast<std::size_t>(settings.buttonIcons)];
            }
            if (settings.mapHeight > 0)
            {
                root["mapResolution"] = settings.mapHeight;
            }
            return root;
        }

        void Save(const Settings& settings)
        {
            if (!SaveFile(File(), ToJson(settings).dump(4) + '\n'))
            {
                log::Warning("Couldn't save the mod's settings to {}", log::ToUtf8(File()));
            }
        }

        // Read from the file on first use (see Log.cpp for why this is a function).
        Settings& Current()
        {
            static Settings settings = Load();
            return settings;
        }

        template <class T>
        void Change(T Settings::*setting, T value)
        {
            if (Current().*setting != value)
            {
                Current().*setting = value;
                Save(Current());
            }
        }
    }

    std::string Describe()
    {
        return ToJson(Current()).dump();
    }

    Menus MenuLanguage()
    {
        return Current().menuLanguage;
    }

    void SetMenuLanguage(Menus language)
    {
        Change(&Settings::menuLanguage, language);
    }

    Buttons ButtonIcons()
    {
        return Current().buttonIcons;
    }

    void SetButtonIcons(Buttons buttons)
    {
        Change(&Settings::buttonIcons, buttons);
    }

    bool Panorama()
    {
        return Current().panorama;
    }

    void SetPanorama(bool on)
    {
        Change(&Settings::panorama, on);
    }

    bool MapFog()
    {
        return Current().mapFog;
    }

    void SetMapFog(bool on)
    {
        Change(&Settings::mapFog, on);
    }

    bool MapTerritories()
    {
        return Current().mapTerritories;
    }

    void SetMapTerritories(bool on)
    {
        Change(&Settings::mapTerritories, on);
    }

    int MapHeight()
    {
        return Current().mapHeight;
    }

    void SetMapHeight(int pixels)
    {
        Change(&Settings::mapHeight, pixels);
    }
}
