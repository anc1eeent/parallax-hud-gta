#include "games/sa/ModSettings.h"

#include <nlohmann/json.hpp>

#include <filesystem>
#include <fstream>
#include <ios>

#include "core/Log.h"
#include "core/Module.h"

namespace parallax::sa::mod_settings
{
    namespace
    {
        using nlohmann::json;

        struct Settings
        {
            bool mapFog = true;
        };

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
            if (const auto fog = root.find("mapFog"); fog != root.end() && fog->is_boolean())
            {
                settings.mapFog = fog->get<bool>();
            }
            return settings;
        }

        void Save(const Settings& settings)
        {
            std::ofstream file(File(), std::ios::trunc);
            file << json{{"mapFog", settings.mapFog}}.dump(4) << '\n';
            if (!file)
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
    }

    bool MapFog()
    {
        return Current().mapFog;
    }

    void SetMapFog(bool on)
    {
        if (on != Current().mapFog)
        {
            Current().mapFog = on;
            Save(Current());
        }
    }
}
