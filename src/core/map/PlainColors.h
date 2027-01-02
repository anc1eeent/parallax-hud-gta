// The simple look of a map: only land, water and roads, each in one color, without light, buildings and small things.
//
// Only mathematics: nothing here depends on a game or on Direct3D.

#pragma once

#include <algorithm>
#include <cstdint>

namespace parallax::map
{
    // 0xRRGGBB
    struct PlainColors
    {
        std::uint32_t land = 0;
        std::uint32_t water = 0;
        std::uint32_t track = 0; // dirt roads and railways
        std::uint32_t road = 0;
        std::uint32_t highway = 0;
        std::uint32_t highwayEdge = 0;

        bool operator==(const PlainColors&) const = default;
    };

    // The colors between `a` (part = 0) and `b` (part = 1).
    constexpr PlainColors Mix(const PlainColors& a, const PlainColors& b, float part)
    {
        const auto mix = [part](std::uint32_t from, std::uint32_t to)
        {
            std::uint32_t color = 0;
            for (int shift = 0; shift < 24; shift += 8)
            {
                const auto low = static_cast<float>(from >> shift & 0xFF);
                const auto high = static_cast<float>(to >> shift & 0xFF);
                color |= static_cast<std::uint32_t>(low + (high - low) * part + 0.5f) << shift;
            }
            return color;
        };
        return {mix(a.land, b.land), mix(a.water, b.water),     mix(a.track, b.track),
                mix(a.road, b.road), mix(a.highway, b.highway), mix(a.highwayEdge, b.highwayEdge)};
    }

    // How dark it is outside: 0 by day, 1 at night, and something between at dawn and at dusk. `hour` is from 0 to 24.
    constexpr float Darkness(float hour)
    {
        constexpr float kDawn = 5.5f;
        constexpr float kDay = 7.0f;
        constexpr float kDusk = 19.5f;
        constexpr float kNight = 21.0f;
        const float morning = (kDay - hour) / (kDay - kDawn);
        const float evening = (hour - kDusk) / (kNight - kDusk);
        return std::clamp(std::max(morning, evening), 0.0f, 1.0f);
    }
}
