// The zones in the game's memory: rectangles with a name.

#pragma once

#include <plugin.h>
#include <CTheZones.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>

namespace parallax::sa
{
    // plugin-sdk has a CZone too, but its size is wrong.
    struct GameZone
    {
        char label[8];
        char textKey[8]; // not terminated if it has eight letters
        std::int16_t x1, y1, z1;
        std::int16_t x2, y2, z2;
        std::int16_t info; // the index of what else the game knows about it
        std::uint8_t type;
        std::uint8_t level;
    };
    static_assert(sizeof(GameZone) == 0x20);

    // The first one is the whole map. plugin-sdk calls them "info zones"; the game itself says "navigation zones".
    inline std::span<const GameZone> GameZones()
    {
        return {reinterpret_cast<const GameZone*>(CTheZones::ZoneInfoArray),
                static_cast<std::size_t>(std::max<short>(CTheZones::TotalNumberOfInfoZones, 0))};
    }
}
