// The territories that the gangs of Los Santos fight for.

#pragma once

#include <vector>

#include "core/render/Color.h"
#include "games/sa/map/Districts.h"

namespace parallax::sa
{
    struct Territory
    {
        Area area;
        render::Color color; // its opacity tells how strong the gang is there
        int gang = 0;        // 0 to 2: Ballas, Grove Street Families, Vagos
        bool attacked = false;
    };

    // What the stock map would show now. Empty before the gang wars begin.
    std::vector<Territory> ReadTerritories();
}
