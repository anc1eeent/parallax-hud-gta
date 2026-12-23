#include "games/sa/Missions.h"

#include <nlohmann/json.hpp>

#include <filesystem>
#include <fstream>
#include <string>
#include <unordered_map>

#include "core/Log.h"
#include "core/Module.h"

namespace parallax::sa::missions
{
    namespace
    {
        using nlohmann::json;

        // Summaries by simplified mission name. A function-local static, constructed on first use
        // (see Log.cpp for why).
        std::unordered_map<std::string, std::string>& Summaries()
        {
            static std::unordered_map<std::string, std::string> summaries;
            return summaries;
        }

        // Lists of missions don't agree on capitals, punctuation and a leading "The", so names are compared
        // without them: "Nines And AK's" and "Nines and AKs" are the same mission.
        std::string Simplified(std::string_view name)
        {
            std::string simplified;
            for (const char letter : name)
            {
                if (letter >= 'A' && letter <= 'Z')
                {
                    simplified += static_cast<char>(letter - 'A' + 'a');
                }
                else if ((letter >= 'a' && letter <= 'z') || (letter >= '0' && letter <= '9'))
                {
                    simplified += letter;
                }
            }
            if (simplified.starts_with("the"))
            {
                simplified.erase(0, 3);
            }
            return simplified;
        }
    }

    void Install()
    {
        const std::filesystem::path path = AssetDirectory() / "missions.json";
        std::ifstream file(path);
        if (!file)
        {
            log::Warning("Mission summaries not found: {}", log::ToUtf8(path));
            return;
        }

        const json root = json::parse(file, nullptr, false, true); // comments are allowed
        if (!root.is_object() || !root.contains("missions") || !root["missions"].is_object())
        {
            log::Error("missions.json must be a JSON object with a \"missions\" object");
            return;
        }
        for (const auto& [name, summary] : root["missions"].items())
        {
            if (summary.is_string())
            {
                Summaries()[Simplified(name)] = summary.get<std::string>();
            }
        }
        log::Info("Loaded {} mission summaries", Summaries().size());
    }

    std::string_view Summary(std::string_view name)
    {
        const auto found = Summaries().find(Simplified(name));
        return found != Summaries().end() ? std::string_view(found->second) : std::string_view();
    }
}
