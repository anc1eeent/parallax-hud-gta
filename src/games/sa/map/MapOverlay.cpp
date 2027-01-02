#include "games/sa/map/MapOverlay.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <span>
#include <utility>

#include "core/map/Outline.h"
#include "core/render/Color.h"
#include "games/sa/map/MapRoute.h"

namespace parallax::sa
{
    namespace
    {
        // The cover has a pixel for every eight meters. Fog alone is soft and needs only half of that.
        constexpr int kSharpSide = 1024;
        constexpr int kSoftSide = 512;

        // The dark blue of GTA 6's fog. The shape of the land can still be made out below it.
        constexpr render::Color kFogColor = render::Color::FromHex(0x1B2342).WithAlpha(236);

        // The gangs' own colors, a little lighter than on the radar: 0xAARRGGBB.
        constexpr std::array<std::uint32_t, 3> kGangColors{0xE0B45AD6, 0xE04CB04A, 0xE0E9BE34};
        constexpr std::uint32_t kAttackColor = 0xFFE5342F;

        // Lays a color over a pixel whose color is multiplied by its opacity.
        std::uint32_t Blend(std::uint32_t below, render::Color color, float opacity)
        {
            const float part = opacity * color.a / 255.0f;
            const auto channel = [&](std::uint8_t above, int shift)
            {
                const float mixed = above * part + static_cast<float>(below >> shift & 0xFF) * (1.0f - part);
                return static_cast<std::uint32_t>(mixed + 0.5f) << shift;
            };
            return channel(255, 24) | channel(color.r, 16) | channel(color.g, 8) | channel(color.b, 0);
        }

        std::uint32_t ToLineColor(render::Color color)
        {
            return static_cast<std::uint32_t>(color.a) << 24 | color.r << 16 | color.g << 8 | color.b;
        }

        // The parts of a closed line that lie outside of the fog.
        std::vector<map::Line> OutsideOfFog(map::Line line, const Fog& fog)
        {
            const auto isHidden = [&fog](const map::Vector& place) { return fog.Hides(place.x, place.y); };
            const auto hidden = std::ranges::find_if(line.points, isHidden);
            if (fog.Empty() || hidden == line.points.end())
            {
                return {std::move(line)};
            }
            // It begins in the fog now, so no part of it is cut in two where the line begins.
            std::ranges::rotate(line.points, hidden);
            std::vector<map::Line> parts;
            bool wasHidden = true;
            for (const map::Vector& place : line.points)
            {
                const bool isPlaceHidden = isHidden(place);
                if (!isPlaceHidden)
                {
                    if (wasHidden)
                    {
                        parts.push_back({{}, false, line.color, line.width, line.glow});
                    }
                    parts.back().points.push_back(place);
                }
                wasHidden = isPlaceHidden;
            }
            return parts;
        }

        // How much of a pixel, whose near side is at `at`, lies between two coordinates; all in pixels.
        float Covered(float from, float to, int at)
        {
            const float side = static_cast<float>(at);
            return std::clamp(std::min(to, side + 1.0f) - std::max(from, side), 0.0f, 1.0f);
        }
    }

    void MapOverlay::Read(const Districts& districts, const map::HeightGrid& ground, const Fog& fog, bool showTerritories)
    {
        districts_ = &districts;
        ground_ = &ground;
        fog_ = &fog;
        bordered_ = nullptr;
        border_.clear();
        route_.clear();
        territories_ = ReadTerritories();
        showTerritories_ = showTerritories;
        peaceful_ = Outline(false);
        attacked_ = Outline(true);
        MakeCover();
        CollectLines();
    }

    void MapOverlay::ShowTerritories(bool show)
    {
        if (show != showTerritories_)
        {
            showTerritories_ = show;
            MakeCover();
            CollectLines();
        }
    }

    std::vector<map::Line> MapOverlay::Outline(bool attacked) const
    {
        // Every territory is won or lost alone, so each has its own frame, also beside others of the same gang. The frames
        // of neighbors stand side by side.
        constexpr float kInset = 2.5f; // meters
        std::vector<map::Line> lines;
        for (const Territory& territory : territories_)
        {
            if (territory.attacked != attacked)
            {
                continue;
            }
            const float left = territory.area.left + kInset;
            const float bottom = territory.area.bottom + kInset;
            const float right = territory.area.right - kInset;
            const float top = territory.area.top - kInset;
            const std::vector<map::GroundPoint> corners{{left, bottom}, {right, bottom}, {right, top}, {left, top}};
            const std::uint32_t color = attacked          ? kAttackColor
                                        : territory.frame ? ToLineColor(*territory.frame)
                                                          : kGangColors[territory.gang];
            map::Line frame{map::LayOnGround(corners, true, *ground_), true, color, attacked ? 4.0f : 2.0f, 0.0f};
            std::ranges::move(OutsideOfFog(std::move(frame), *fog_), std::back_inserter(lines));
        }
        return lines;
    }

    void MapOverlay::MakeCover()
    {
        const Fog& fog = *fog_;
        const std::span<const Territory> territories =
            showTerritories_ ? std::span<const Territory>(territories_) : std::span<const Territory>();
        map::Cover& cover = overlay_.cover;
        ++overlay_.coverVersion;
        if (territories.empty() && fog.Empty())
        {
            cover = {};
            return;
        }
        const int side = territories.empty() ? kSoftSide : kSharpSide;
        const float pixel = map::kCoverSide / static_cast<float>(side);
        cover.side = side;
        cover.pixels.assign(static_cast<std::size_t>(side) * side, 0);

        const auto toPixels = [&](float meters) { return (meters + map::kCoverSide * 0.5f) / pixel; };
        const auto first = [&](float from) { return std::clamp(static_cast<int>(from), 0, side); };
        const auto end = [&](float to) { return std::clamp(static_cast<int>(std::ceil(to)), 0, side); };
        for (const Territory& territory : territories)
        {
            const float left = toPixels(territory.area.left);
            const float right = toPixels(territory.area.right);
            const float bottom = toPixels(territory.area.bottom);
            const float top = toPixels(territory.area.top);
            for (int y = first(bottom); y < end(top); ++y)
            {
                std::uint32_t* row = cover.pixels.data() + static_cast<std::ptrdiff_t>(y) * side;
                for (int x = first(left); x < end(right); ++x)
                {
                    row[x] = Blend(row[x], territory.color, Covered(left, right, x) * Covered(bottom, top, y));
                }
            }
        }
        if (fog.Empty())
        {
            return;
        }

        // Most of the fog lies over nothing else, and there its colors are known in advance.
        std::array<std::uint32_t, 256> steps{};
        for (std::size_t i = 0; i < steps.size(); ++i)
        {
            steps[i] = Blend(0, kFogColor, static_cast<float>(i) / 255.0f);
        }
        std::vector<float> densities(static_cast<std::size_t>(side));
        const float west = 0.5f * pixel - map::kCoverSide * 0.5f;
        for (int y = 0; y < side; ++y)
        {
            fog.Densities(west, west + static_cast<float>(y) * pixel, pixel, densities);
            std::uint32_t* row = cover.pixels.data() + static_cast<std::ptrdiff_t>(y) * side;
            for (int x = 0; x < side; ++x)
            {
                const float density = densities[static_cast<std::size_t>(x)];
                row[x] = row[x] == 0 ? steps[static_cast<std::size_t>(density * 255.0f + 0.5f)]
                                     : Blend(row[x], kFogColor, density);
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
        route_ = LinesOf(std::move(points));
        CollectLines();
    }

    void MapOverlay::Update()
    {
        if (attacked_.empty() || !showTerritories_)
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
        lines.clear();
        if (showTerritories_)
        {
            lines = peaceful_;
            if (flash_)
            {
                lines.insert(lines.end(), attacked_.begin(), attacked_.end());
            }
        }
        lines.insert(lines.end(), border_.begin(), border_.end());
        lines.insert(lines.end(), route_.begin(), route_.end());
        ++overlay_.linesVersion;
    }
}
