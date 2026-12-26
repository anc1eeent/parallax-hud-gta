// What lies on the ground of the map: the route to the waypoint, the border of the district that the player points
// at, the territories of the gangs, and the fog.

#pragma once

#include <chrono>
#include <vector>

#include "core/map/HeightGrid.h"
#include "core/map/Overlay.h"
#include "games/sa/map/Districts.h"
#include "games/sa/map/Fog.h"
#include "games/sa/map/Territories.h"

namespace parallax::sa
{
    class MapOverlay
    {
    public:
        // Call when the map opens. The districts and the ground have to stay where they are until the next call.
        void Read(const Districts& districts, const map::HeightGrid& ground, const Fog& fog);

        // Null for none. Costs nothing as long as it is the same one.
        void ShowBorder(const District* district);

        // A line through these places; no places for no route.
        void ShowRoute(std::vector<map::Vector> points);

        // Lets the territories that are under attack flash. Call once per frame.
        void Update();

        const map::Overlay& Get() const
        {
            return overlay_;
        }

    private:
        using Clock = std::chrono::steady_clock;

        // Lines around a part of the territories, as far as they are known.
        std::vector<map::Line> Outline(const std::vector<Territory>& territories, bool attacked, const Fog& fog) const;
        void MakeCover(const std::vector<Territory>& territories, const Fog& fog);
        void CollectLines();

        const Districts* districts_ = nullptr;
        const map::HeightGrid* ground_ = nullptr;
        const District* bordered_ = nullptr;
        std::vector<map::Line> border_;
        std::vector<map::Line> route_;
        std::vector<map::Line> territories_;
        std::vector<map::Line> attacked_;
        bool flash_ = false;
        map::Overlay overlay_;
    };
}
