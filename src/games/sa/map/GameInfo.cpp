#include "games/sa/map/GameInfo.h"

#include <plugin.h>
#include <CClock.h>
#include <CLocalisation.h>
#include <CMenuManager.h>
#include <CRadar.h>
#include <CTheScripts.h>
#include <CWorld.h>
#include <common.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <format>

#include "games/sa/Localization.h"

namespace parallax::sa::game_info
{
    Player FindPlayer()
    {
        // The game's own map uses this function too. It takes a player in an interior back to its door.
        const CVector place = FindPlayerCentreOfWorld_NoInteriorShift(0);
        return {place.x, place.y, place.z, FindPlayerHeading(0)};
    }

    bool MarksHidden()
    {
        return CTheScripts::HideAllFrontEndMapBlips || CTheScripts::bPlayerIsOffTheMap;
    }

    std::optional<Place> Waypoint()
    {
        const int handle = FrontEndMenuManager.m_nTargetBlipIndex; // 0 without a waypoint
        const int index = handle != 0 ? CRadar::GetActualBlipArrayIndex(handle) : -1;
        if (index < 0)
        {
            return std::nullopt;
        }
        const CVector& place = CRadar::ms_RadarTrace[index].m_vecPos;
        return Place{place.x, place.y};
    }

    bool SetWaypoint(Place place)
    {
        RemoveWaypoint();
        // As the stock map does it, down to the height of 0.
        char script[] = "CODEWAY";
        const int handle = CRadar::SetCoordBlip(BLIP_COORD, CVector(place.x, place.y, 0.0f), BLIP_COLOUR_RED,
                                                BLIP_DISPLAY_BLIP_ONLY, script);
        if (handle == -1)
        {
            return false;
        }
        CRadar::SetBlipSprite(handle, RADAR_SPRITE_WAYPOINT);
        FrontEndMenuManager.m_nTargetBlipIndex = handle;
        return true;
    }

    void RemoveWaypoint()
    {
        if (FrontEndMenuManager.m_nTargetBlipIndex != 0)
        {
            CRadar::ClearBlip(FrontEndMenuManager.m_nTargetBlipIndex);
            FrontEndMenuManager.m_nTargetBlipIndex = 0;
        }
    }

    std::string WaypointName()
    {
        return localization::GameName("LG_49"); // from the legend of the stock map
    }

    std::string Distance(float meters)
    {
        static constexpr localization::Text kFeet{localization::Same("ft", "фт", "фт")};
        static constexpr localization::Text kMiles{localization::Same("mi", "миль", "миль")};
        static constexpr localization::Text kMeters{localization::Same("m", "м", "м")};
        static constexpr localization::Text kKilometers{localization::Same("km", "км", "км")};
        if (!CLocalisation::Metric())
        {
            constexpr float kFeetInMeter = 3.28084f;
            constexpr float kMetersInMile = 1609.344f;
            const float feet = meters * kFeetInMeter;
            return feet < 1000.0f ? std::format("{:.0f} {}", feet, Tr(kFeet))
                                   : std::format("{:.2f} {}", meters / kMetersInMile, Tr(kMiles));
        }
        if (meters < 1000.0f)
        {
            return std::format("{:.0f} {}", meters, Tr(kMeters));
        }
        // Every language but English writes a comma in its numbers.
        std::string kilometers = std::format("{:.2f} {}", meters / 1000.0f, Tr(kKilometers));
        if (localization::Current() != localization::Language::English)
        {
            std::ranges::replace(kilometers, '.', ',');
        }
        return kilometers;
    }

    std::string RoughDistance(float meters)
    {
        constexpr float kFoot = 1.0f / 3.28084f;
        const bool metric = CLocalisation::Metric();
        const float step = metric ? 10.0f : 50.0f * kFoot;
        // From there on the number is in kilometers or miles, and changes slowly enough.
        const float large = metric ? 1000.0f : 1000.0f * kFoot;
        return Distance(meters < large ? std::max(std::round(meters / step), 1.0f) * step : meters);
    }

    float Hour()
    {
        return static_cast<float>(CClock::ms_nGameClockHours) + static_cast<float>(CClock::ms_nGameClockMinutes) / 60.0f;
    }

    std::string Time()
    {
        return std::format("{:02}:{:02}", static_cast<int>(CClock::ms_nGameClockHours),
                           static_cast<int>(CClock::ms_nGameClockMinutes));
    }

    std::string Money()
    {
        // The amount on the game's HUD counts up to this one and may lag behind.
        return Dollars(CWorld::Players[CWorld::PlayerInFocus].m_nMoney);
    }

    std::string Dollars(long long amount)
    {
        std::string digits = std::to_string(std::llabs(amount));
        for (int place = static_cast<int>(digits.size()) - 3; place > 0; place -= 3)
        {
            digits.insert(static_cast<std::size_t>(place), ",");
        }
        return (amount < 0 ? "-$" : "$") + digits;
    }
}
