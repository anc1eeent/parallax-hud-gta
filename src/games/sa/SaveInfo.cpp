#include "games/sa/SaveInfo.h"

#include <array>
#include <cstdint>
#include <cstring>
#include <fstream>

#include "core/Log.h"

namespace parallax::sa::save
{
    namespace
    {
        // A save file is a sequence of blocks, each starting with the tag "BLOCK". The first block holds
        // the game's "simple variables" (CSimpleVariablesSaveStructure, 0x138 bytes). Field offsets
        // follow gta-reversed and were checked against a real save.
        constexpr std::array<char, 5> kBlockTag{'B', 'L', 'O', 'C', 'K'};
        constexpr std::size_t kSimpleVariablesSize = 0x138;

        constexpr std::size_t kSaveName = 4; // 100 characters
        constexpr std::size_t kSaveNameLength = 100;
        constexpr std::size_t kCameraPosition = 112; // 3 floats
        constexpr std::size_t kHours = 134;
        constexpr std::size_t kMinutes = 135;
        constexpr std::size_t kNewWeather = 170;    // int16, the weather the game is blending towards
        constexpr std::size_t kForcedWeather = 172; // int16, -1 unless a script forced the weather
        constexpr std::size_t kArea = 196;          // int32, 0 outside, an interior number inside

        constexpr short kLastWeather = 22;

        template <class T>
        T ReadAt(const std::array<char, kSimpleVariablesSize>& data, std::size_t offset)
        {
            T value{};
            std::memcpy(&value, data.data() + offset, sizeof(T));
            return value;
        }
    }

    std::optional<Info> Read(const std::filesystem::path& file)
    {
        std::ifstream stream(file, std::ios::binary);
        if (!stream)
        {
            return std::nullopt;
        }

        std::array<char, kBlockTag.size()> tag{};
        std::array<char, kSimpleVariablesSize> data{};
        stream.read(tag.data(), tag.size());
        stream.read(data.data(), data.size());
        if (!stream || tag != kBlockTag)
        {
            log::Warning("Not a GTA SA save: {}", log::ToUtf8(file));
            return std::nullopt;
        }

        Info info;
        for (std::size_t i = 0; i < kSaveNameLength && data[kSaveName + i] != '\0'; ++i)
        {
            info.name += data[kSaveName + i];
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
