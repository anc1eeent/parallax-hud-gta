// What lies on the ground of the map: for now the border of the district that the player points at.

#pragma once

#include <vector>

#include "core/map/HeightGrid.h"
#include "core/map/Overlay.h"
#include "games/sa/map/Districts.h"

namespace parallax::sa
{
    class MapOverlay
    {
    public:
        // Call when the map opens. The districts and the ground have to stay where they are until the next call.
        void Read(const Districts& districts, const map::HeightGrid& ground);

        // Null for none. Costs nothing as long as it is the same one.
        void ShowBorder(const District* district);

        const map::Overlay& Get() const
        {
            return overlay_;
        }

    private:
        void CollectLines();

        const Districts* districts_ = nullptr;
        const map::HeightGrid* ground_ = nullptr;
        const District* bordered_ = nullptr;
        std::vector<map::Line> border_;
        map::Overlay overlay_;
    };
}
