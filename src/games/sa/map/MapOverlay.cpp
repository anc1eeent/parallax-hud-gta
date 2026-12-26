#include "games/sa/map/MapOverlay.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <utility>

#include "core/map/Outline.h"
#include "core/map/Scene.h"

namespace parallax::sa
{
    namespace
    {
        // The cover has a pixel for every six meters.
        constexpr int kCoverSide = 1024;
        constexpr float kPixel = map::kLightSide / kCoverSide;

        // The gangs' own colors, a little lighter than on the radar: 0xAARRGGBB.
        constexpr std::array<std::uint32_t, 3> kGangColors{0xE0B45AD6, 0xE04CB04A, 0xE0E9BE34};
        constexpr std::uint32_t kAttackColor = 0xFFE5342F;
        // The color of the waypoint's pin, on a dark line that sets it off from white roads.
        constexpr std::uint32_t kRouteColor = 0xFF27DCC0;
        constexpr std::uint32_t kRouteShade = 0xB0123A3C;

        // How much of a pixel, whose near side is at `at`, lies between two coordinates; all in pixels.
        float Covered(float from, float to, int at)
        {
            const float side = static_cast<float>(at);
            return std::clamp(std::min(to, side + 1.0f) - std::max(from, side), 0.0f, 1.0f);
        }
    }

    void MapOverlay::Read(const Districts& districts, const map::HeightGrid& ground)
    {
        districts_ = &districts;
        ground_ = &ground;
        bordered_ = nullptr;
        border_.clear();
        route_.clear();
        const std::vector<Territory> territories = ReadTerritories();
        territories_ = Outline(territories, false);
        attacked_ = Outline(territories, true);
        MakeCover(territories);
        CollectLines();
    }

    std::vector<map::Line> MapOverlay::Outline(const std::vector<Territory>& territories, bool attacked) const
    {
        std::vector<map::Line> lines;
        for (int gang = 0; gang < static_cast<int>(kGangColors.size()); ++gang)
        {
            std::vector<Area> areas;
            std::vector<float> xs;
            std::vector<float> ys;
            for (const Territory& territory : territories)
            {
                if (territory.gang == gang && territory.attacked == attacked)
                {
                    areas.push_back(territory.area);
                    xs.insert(xs.end(), {territory.area.left, territory.area.right});
                    ys.insert(ys.end(), {territory.area.bottom, territory.area.top});
                }
            }
            const auto inside = [&](float x, float y)
            { return std::ranges::any_of(areas, [&](const Area& area) { return area.Contains(x, y); }); };
            for (const auto& line : map::TraceBorders(std::move(xs), std::move(ys), inside, 0.0f))
            {
                lines.push_back({map::LayOnGround(line, true, *ground_), true, attacked ? kAttackColor : kGangColors[gang],
                                 attacked ? 4.0f : 2.0f, 0.0f});
            }
        }
        return lines;
    }

    void MapOverlay::MakeCover(const std::vector<Territory>& territories)
    {
        map::Cover& cover = overlay_.cover;
        ++overlay_.coverVersion;
        if (territories.empty())
        {
            cover = {};
            return;
        }
        cover.side = kCoverSide;
        cover.pixels.assign(static_cast<std::size_t>(kCoverSide) * kCoverSide, 0);
        const auto toPixels = [](float meters) { return (meters + map::kLightSide * 0.5f) / kPixel; };
        for (const Territory& territory : territories)
        {
            const float left = toPixels(territory.area.left);
            const float right = toPixels(territory.area.right);
            const float bottom = toPixels(territory.area.bottom);
            const float top = toPixels(territory.area.top);
            const auto first = [](float from) { return std::clamp(static_cast<int>(from), 0, kCoverSide); };
            const auto end = [](float to) { return std::clamp(static_cast<int>(std::ceil(to)), 0, kCoverSide); };
            for (int y = first(bottom); y < end(top); ++y)
            {
                std::uint32_t* row = cover.pixels.data() + static_cast<std::ptrdiff_t>(y) * kCoverSide;
                for (int x = first(left); x < end(right); ++x)
                {
                    const float opacity = Covered(left, right, x) * Covered(bottom, top, y) * territory.color.a / 255.0f;
                    const auto channel = [&](std::uint8_t color, int shift)
                    {
                        const float below = static_cast<float>(row[x] >> shift & 0xFF);
                        return static_cast<std::uint32_t>(std::min(color * opacity + below * (1.0f - opacity), 255.0f))
                               << shift;
                    };
                    row[x] = channel(255, 24) | channel(territory.color.r, 16) | channel(territory.color.g, 8) |
                             channel(territory.color.b, 0);
                }
            }
        }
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

    void MapOverlay::ShowRoute(std::vector<map::Vector> points)
    {
        if (points.empty() && route_.empty())
        {
            return;
        }
        route_.clear();
        if (!points.empty())
        {
            route_.push_back({points, false, kRouteShade, 8.0f, 0.0f});
            route_.push_back({std::move(points), false, kRouteColor, 5.0f, 0.0f});
        }
        CollectLines();
    }

    void MapOverlay::Update()
    {
        if (attacked_.empty())
        {
            return;
        }
        // Every change draws the map again, so the flash is a slow one.
        constexpr auto kHalfFlash = std::chrono::milliseconds(500);
        const bool flash = Clock::now().time_since_epoch() / kHalfFlash % 2 == 0;
        if (flash != flash_)
        {
            flash_ = flash;
            CollectLines();
        }
    }

    // From the lowest to the highest.
    void MapOverlay::CollectLines()
    {
        std::vector<map::Line>& lines = overlay_.lines;
        lines = territories_;
        if (flash_)
        {
            lines.insert(lines.end(), attacked_.begin(), attacked_.end());
        }
        lines.insert(lines.end(), border_.begin(), border_.end());
        lines.insert(lines.end(), route_.begin(), route_.end());
        ++overlay_.linesVersion;
    }
}
