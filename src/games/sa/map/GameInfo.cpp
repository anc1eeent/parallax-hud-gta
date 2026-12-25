#include "games/sa/map/GameInfo.h"

#include <plugin.h>
#include <CClock.h>
#include <CTheScripts.h>
#include <CTheZones.h>
#include <CWorld.h>
#include <common.h>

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

    std::string PlaceName(float x, float y, float z)
    {
        CZone* zone = CTheZones::FindSmallestZoneForPosition(CVector(x, y, z), false);
        const char* name = zone ? zone->GetTranslatedName() : nullptr;
        return name ? localization::FromGame(name) : std::string();
    }

    std::string Time()
    {
        return std::format("{:02}:{:02}", static_cast<int>(CClock::ms_nGameClockHours),
                           static_cast<int>(CClock::ms_nGameClockMinutes));
    }

    std::string Money()
    {
        // The amount on the game's HUD counts up to this one and may lag behind.
        const long long money = CWorld::Players[CWorld::PlayerInFocus].m_nMoney;
        std::string digits = std::to_string(std::llabs(money));
        for (int place = static_cast<int>(digits.size()) - 3; place > 0; place -= 3)
        {
            digits.insert(static_cast<std::size_t>(place), ",");
        }
        return (money < 0 ? "-$" : "$") + digits;
    }
}
