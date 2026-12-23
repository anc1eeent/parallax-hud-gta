#include "games/sa/SaveInfo.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string_view>

#include "core/Log.h"

namespace parallax::sa::save
{
    namespace
    {
        // A save file is a sequence of blocks, each starting with the tag "BLOCK". The first block holds
        // the game's "simple variables" (CSimpleVariablesSaveStructure, 0x138 bytes). Field offsets
        // follow gta-reversed.
        constexpr std::string_view kBlockTag = "BLOCK";
        constexpr std::size_t kSimpleVariablesSize = 0x138;

        constexpr std::size_t kSaveName = 4; // 100 characters
        constexpr std::size_t kSaveNameLength = 100;
        constexpr std::size_t kCameraPosition = 112; // 3 floats
        constexpr std::size_t kHours = 134;
        constexpr std::size_t kMinutes = 135;
        constexpr std::size_t kNewWeather = 170;    // int16, the weather the game is blending towards
        constexpr std::size_t kForcedWeather = 172; // int16, -1 unless a script forced the weather
        constexpr std::size_t kArea = 196;          // int32, 0 outside, an interior number inside

        constexpr std::size_t kSystemTime = 286;    // SYSTEMTIME: eight 16-bit numbers

        // Other blocks, by their place in the file. Both start with the value that is needed here.
        constexpr int kZonesBlock = 10; // int32, the town the player was last outdoors in (eLevelName)
        constexpr int kStatsBlock = 16; // float, the progress made in the game (STAT_PROGRESS_MADE)

        constexpr int kLevelCount = 4;
        constexpr float kFullProgress = 187.0f; // the game counts this as 100%

        constexpr short kLastWeather = 22;

        template <class T>
        T ReadAt(std::string_view data, std::size_t offset)
        {
            T value{};
            std::memcpy(&value, data.data() + offset, sizeof(T));
            return value;
        }

        // The game's fonts number accented letters in their own way, from 0x80. The same letters in UTF-8.
        constexpr std::array kGameLetters{
            "À", "Á", "Â", "Ä", "Æ", "Ç", "È", "É", "Ê", "Ë", "Ì", "Í", "Î", "Ï", "Ò", "Ó",
            "Ô", "Ö", "Ù", "Ú", "Û", "Ü", "ß", "à", "á", "â", "ä", "æ", "ç", "è", "é", "ê",
            "ë", "ì", "í", "î", "ï", "ò", "ó", "ô", "ö", "ù", "ú", "û", "ü", "Ñ", "ñ", "¿",
        };
        constexpr unsigned char kFirstGameLetter = 0x80;

        std::string ToUtf8(char letter)
        {
            const auto code = static_cast<unsigned char>(letter);
            if (code >= ' ' && code < 0x7F)
            {
                return std::string(1, letter);
            }
            if (code >= kFirstGameLetter && code < kFirstGameLetter + kGameLetters.size())
            {
                return kGameLetters[code - kFirstGameLetter];
            }
            return "?";
        }

        std::optional<Date> ReadDate(std::string_view data)
        {
            const auto field = [&](std::size_t index)
            { return static_cast<int>(ReadAt<std::uint16_t>(data, kSystemTime + index * sizeof(std::uint16_t))); };
            // The third number, skipped here, is the day of the week.
            const Date date{.year = field(0), .month = field(1), .day = field(3), .hour = field(4), .minute = field(5)};
            if (date.year < 2004 || date.year > 9999 || date.month < 1 || date.month > 12 || date.day < 1 ||
                date.day > 31 || date.hour > 23 || date.minute > 59)
            {
                return std::nullopt;
            }
            return date;
        }

        // The first value of a block. The blocks in between have varying sizes, so it is found by counting the
        // tags. Nothing if the file ends earlier.
        template <class T>
        std::optional<T> FirstValue(std::string_view file, int block)
        {
            std::size_t start = 0;
            for (int i = 0; i <= block; ++i)
            {
                start = file.find(kBlockTag, start);
                if (start == std::string_view::npos)
                {
                    return std::nullopt;
                }
                start += kBlockTag.size();
            }
            if (start + sizeof(T) > file.size())
            {
                return std::nullopt;
            }
            return ReadAt<T>(file, start);
        }
    }

    std::optional<Info> Read(const std::filesystem::path& file)
    {
        std::ifstream stream(file, std::ios::binary);
        if (!stream)
        {
            return std::nullopt;
        }

        const std::string contents{std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>()};
        const std::string_view all = contents;
        if (all.size() < kBlockTag.size() + kSimpleVariablesSize || !all.starts_with(kBlockTag))
        {
            log::Warning("Not a GTA SA save: {}", log::ToUtf8(file));
            return std::nullopt;
        }

        const std::string_view data = all.substr(kBlockTag.size(), kSimpleVariablesSize);
        Info info;
        for (std::size_t i = 0; i < kSaveNameLength && data[kSaveName + i] != '\0'; ++i)
        {
            info.name += ToUtf8(data[kSaveName + i]);
        }
        info.date = ReadDate(data);
        if (const auto level = FirstValue<std::int32_t>(all, kZonesBlock); level && *level >= 0 && *level < kLevelCount)
        {
            info.level = *level;
        }
        // Written so that a NaN is left out too.
        if (const auto made = FirstValue<float>(all, kStatsBlock); made && *made >= 0.0f && *made <= 1000.0f)
        {
            info.progress = static_cast<int>(std::min(*made / kFullProgress * 100.0f, 100.0f));
        }
        info.cameraPosition = ReadAt<CVector>(data, kCameraPosition);
        info.hour = static_cast<unsigned char>(data[kHours]);
        info.minute = static_cast<unsigned char>(data[kMinutes]);
        info.inInterior = ReadAt<std::int32_t>(data, kArea) != 0;

        const auto forced = ReadAt<std::int16_t>(data, kForcedWeather);
        info.weather = forced >= 0 ? forced : ReadAt<std::int16_t>(data, kNewWeather);

        if (info.hour > 23 || info.minute > 59 || info.weather < 0 || info.weather > kLastWeather)
        {
            log::Warning("Unexpected values in save {}: time {}:{}, weather {}", log::ToUtf8(file.filename()),
                         info.hour, info.minute, info.weather);
            return std::nullopt;
        }
        return info;
    }
}
