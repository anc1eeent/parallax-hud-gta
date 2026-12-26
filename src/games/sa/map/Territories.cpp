#include "games/sa/map/Territories.h"

#include <plugin.h>
#include <CGangWars.h>
#include <CZoneInfo.h>

#include <algorithm>
#include <cstdint>
#include <span>

#include "games/sa/map/GameZones.h"

namespace parallax::sa
{
    namespace
    {
        constexpr int kGangCount = 3; // those that have territories; the other gangs come after them

        // What the game knows about a zone besides its place. plugin-sdk has the structure but not the array.
        CZoneInfo& InfoOf(const GameZone& zone)
        {
            constexpr std::uintptr_t kZoneInfos = 0xBA1DF0;
            return reinterpret_cast<CZoneInfo*>(kZoneInfos)[zone.info];
        }

        enum class RadarMode
        {
            Hidden,
            Shown,
            Flashing, // it is under attack
        };

        RadarMode ModeOf(const CZoneInfo& info)
        {
            return static_cast<RadarMode>(static_cast<std::uint8_t>(info.m_nFlags) >> 5 & 3);
        }
    }

    std::vector<Territory> ReadTerritories()
    {
        std::vector<Territory> territories;
        if (!CGangWars::bGangWarsActive)
        {
            return territories;
        }
        for (const GameZone& zone : GameZones())
        {
            if (zone.info <= 0) // the first one stands for all of the map
            {
                continue;
            }
            CZoneInfo& info = InfoOf(zone);
            if (ModeOf(info) == RadarMode::Hidden || !CGangWars::CanPlayerStartAGangWarHere(&info))
            {
                continue;
            }
            const std::span<const char> strength(info.m_nGangDensity, kGangCount);
            // The colors are made for the dark radar. On this map they are softer.
            const CRGBA& stored = info.m_ZoneColor;
            const render::Color color =
                render::Mix({stored.r, stored.g, stored.b, stored.a}, render::colors::kWhite.WithAlpha(stored.a), 0.28f);
            territories.push_back({{static_cast<float>(zone.x1), static_cast<float>(zone.y1), static_cast<float>(zone.x2),
                                    static_cast<float>(zone.y2)},
                                   color.Faded(0.85f),
                                   static_cast<int>(std::ranges::max_element(strength) - strength.begin()),
                                   ModeOf(info) == RadarMode::Flashing});
        }
        return territories;
    }
}
