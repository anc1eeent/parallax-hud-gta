#include "games/sa/Translations.h"

#include <nlohmann/json.hpp>

#include <filesystem>
#include <fstream>
#include <optional>

#include "core/Log.h"
#include "core/Module.h"

namespace parallax::sa::translations
{
    namespace
    {
        using nlohmann::json;

        std::optional<Translation> Load(const char* fileName)
        {
            const std::filesystem::path path = AssetDirectory() / "translations" / fileName;
            std::ifstream file(path);
            if (!file)
            {
                log::Warning("Translation not found: {}", log::ToUtf8(path));
                return std::nullopt;
            }
            const json root = json::parse(file, nullptr, false);
            if (!root.is_object())
            {
                log::Error("{} is damaged", log::ToUtf8(path));
                return std::nullopt;
            }

            Translation translation;
            // Named, or they would be gone before the loops use them.
            const json names = root.value("names", json::object());
            const json missions = root.value("missions", json::object());
            for (const auto& [key, name] : names.items())
            {
                if (name.is_string())
                {
                    translation.names[key] = name.get<std::string>();
                }
            }
            for (const auto& [key, mission] : missions.items())
            {
                if (mission.is_object())
                {
                    translation.missions[key] = {mission.value("name", ""), mission.value("summary", "")};
                }
            }
            log::Info("Loaded {}: {} names, {} missions", fileName, translation.names.size(), translation.missions.size());
            return translation;
        }
    }

    const Translation* For(localization::Language language)
    {
        // Function-local statics: read on first use, and only once even if that fails.
        if (language == localization::Language::Ukrainian)
        {
            static const std::optional<Translation> ukrainian = Load("uk.json");
            return ukrainian ? &*ukrainian : nullptr;
        }
        if (language == localization::Language::Russian)
        {
            static const std::optional<Translation> russian = Load("ru.json");
            return russian ? &*russian : nullptr;
        }
        if (language == localization::Language::Portuguese)
        {
            static const std::optional<Translation> portuguese = Load("pt.json");
            return portuguese ? &*portuguese : nullptr;
        }
        if (language == localization::Language::Turkish)
        {
            static const std::optional<Translation> turkish = Load("tr.json");
            return turkish ? &*turkish : nullptr;
        }
        return nullptr;
    }
}
