#include "games/sa/map/MapOverlay.h"

#include <utility>

#include "core/map/Outline.h"

namespace parallax::sa
{
    void MapOverlay::Read(const Districts& districts, const map::HeightGrid& ground)
    {
        districts_ = &districts;
        ground_ = &ground;
        bordered_ = nullptr;
        border_.clear();
        CollectLines();
    }

    void MapOverlay::ShowBorder(const District* district)
    {
        if (district == bordered_)
        {
            return;
        }
        bordered_ = district;
        border_.clear();
        if (district && district->kind != District::Kind::State)
        {
            for (const std::vector<map::GroundPoint>& line : districts_->BordersOf(*district))
            {
                border_.push_back({map::LayOnGround(line, true, *ground_), true, 0xF4FFFFFF, 3.4f, 7.0f});
            }
        }
        CollectLines();
    }

    void MapOverlay::CollectLines()
    {
        overlay_.lines = border_;
        ++overlay_.linesVersion;
    }
}
