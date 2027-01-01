#include "games/sa/map/MapMarks.h"

#include <algorithm>
#include <cmath>
#include <limits>

#include "core/render/Color.h"
#include "games/sa/map/MapIcons.h"

namespace parallax::sa
{
    namespace
    {
        using blips::Blip;
        using blips::Section;
        using map_icons::Icon;
        using map_icons::Shape;
        using render::Vec2;

        // Two icons need this distance from each other, in units of the canvas. An icon gives its place up a little
        // later than it takes it, so that it doesn't flicker at the border.
        constexpr float kRoomToAppear = 33.0f;
        constexpr float kRoomToStay = 27.0f;
        constexpr float kGrowSeconds = 0.18f;
        // Marks closer than this, in meters, are at the same place.
        constexpr float kSamePlace = 8.0f;
        constexpr float kPitch = map_icons::kWidth + 5.0f; // of icons in a row

        // Seen from far above, shops among all the other marks are small squares even where they have room. The view of
        // the whole state is without them.
        constexpr float kShopsAppear = 4200.0f; // the camera's distance
        constexpr float kShopsStay = 4600.0f;
        constexpr float kShopsUntil = 6500.0f;

        // How near the cursor has to be to the middle of an icon and of a small square.
        constexpr float kIconReach = 18.0f;
        constexpr float kSquareReach = 10.0f;
        constexpr float kPointedSize = 1.14f;

        constexpr render::Color kSquareColor = render::Color::FromHex(0xEFF4F8);

        bool HasTip(const Blip& blip)
        {
            return blip.shape != Shape::Diamond;
        }
    }

    void MapMarks::Read(const map::HeightGrid& ground)
    {
        blips_ = blips::Read();
        for (Blip& blip : blips_)
        {
            // Scripts sometimes give a height that means "on the ground".
            constexpr float kPlausible = 60.0f;
            const float height = ground.At(blip.x, blip.y);
            if (blip.onGround || std::abs(blip.z - height) > kPlausible)
            {
                blip.z = height;
            }
        }
        marks_.assign(blips_.size(), {});
        FindRoom();
        fresh_ = true;
        placed_.clear();
        pointed_.reset();
        chosen_ = nullptr;
    }

    void MapMarks::Filter(const std::function<bool(const Blip&)>& shown)
    {
        bool changed = false;
        filtered_ = false;
        for (std::size_t i = 0; i < blips_.size(); ++i)
        {
            const bool now = shown(blips_[i]);
            changed = changed || now != marks_[i].shown;
            filtered_ = filtered_ || !now;
            marks_[i].shown = now;
        }
        if (changed)
        {
            FindRoom();
        }
    }

    void MapMarks::FindRoom()
    {
        // The blips are sorted by importance, so only the ones before count.
        for (std::size_t i = 0; i < blips_.size(); ++i)
        {
            Mark& mark = marks_[i];
            mark.apart = std::numeric_limits<float>::max();
            mark.aside = 0;
            if (blips_[i].IsSmall()) // stays where it is, whatever else is there
            {
                continue;
            }
            for (std::size_t j = 0; j < i; ++j)
            {
                if (!marks_[j].shown)
                {
                    continue;
                }
                const float distance = std::hypot(blips_[i].x - blips_[j].x, blips_[i].y - blips_[j].y);
                if (distance < kSamePlace)
                {
                    mark.aside = std::max(mark.aside, marks_[j].aside + 1);
                }
                else
                {
                    mark.apart = std::min(mark.apart, distance);
                }
            }
        }
    }

    render::Rect MapMarks::AreaOf(const Placed& placed) const
    {
        const float half = map_icons::kWidth * 0.5f * blips_[placed.index].size;
        const bool tip = HasTip(blips_[placed.index]);
        return {placed.place.x - half, placed.place.y - (tip ? map_icons::kHeight : half), placed.place.x + half,
                placed.place.y + (tip ? 0.0f : half)};
    }

    void MapMarks::Update(const Projection& projection, std::optional<Vec2> cursor, std::span<const render::Rect> texts,
                          float seconds)
    {
        constexpr float kMargin = 50.0f; // an icon leaves the screen after its place
        const float unitsPerMeter = projection.UnitsPerMeter();
        const float step = fresh_ ? 1.0f : seconds / kGrowSeconds;
        fresh_ = false;
        placed_.clear();
        for (std::size_t i = 0; i < blips_.size(); ++i)
        {
            const Blip& blip = blips_[i];
            Mark& mark = marks_[i];
            // Every mark but the safe houses and the missions keeps to the same zoom when the map is far away.
            const bool shop = !blip.overview && blip.section != Section::Missions && !filtered_;
            mark.icon = !HasTip(blip) || (mark.apart * unitsPerMeter > (mark.icon ? kRoomToStay : kRoomToAppear) &&
                                          (!shop || projection.Distance() < (mark.icon ? kShopsStay : kShopsAppear)));
            mark.grown = std::clamp(mark.grown + (mark.icon ? step : -step), 0.0f, 1.0f);
            std::optional<Vec2> place = projection.Place(blip.x, blip.y, blip.z, kMargin);
            bool isBehindText = false;
            if (place)
            {
                place->x += static_cast<float>(mark.aside) * kPitch * mark.grown;
                const render::Rect area = AreaOf({i, *place});
                isBehindText = std::ranges::any_of(texts, [&area](const render::Rect& text)
                                                   { return area.left < text.right && text.left < area.right &&
                                                            area.top < text.bottom && text.top < area.bottom; });
            }
            const bool visible = mark.shown && !isBehindText && (!shop || projection.Distance() < kShopsUntil);
            mark.opacity = std::clamp(mark.opacity + (visible ? step : -step), 0.0f, 1.0f);
            if (place && mark.opacity > 0.0f)
            {
                placed_.push_back({i, *place});
            }
        }
        std::ranges::sort(placed_, {}, [](const Placed& placed) { return placed.place.y; });

        pointed_.reset();
        if (chosen_)
        {
            const auto chosen = std::ranges::find(placed_, chosen_, [&](const Placed& placed) { return &blips_[placed.index]; });
            if (chosen != placed_.end())
            {
                pointed_ = static_cast<std::size_t>(chosen - placed_.begin());
            }
        }
        else if (cursor)
        {
            pointed_ = FindPointed(*cursor);
        }
    }

    std::optional<std::size_t> MapMarks::FindPointed(Vec2 cursor) const
    {
        std::optional<std::size_t> found;
        float nearest = std::numeric_limits<float>::max();
        for (std::size_t i = 0; i < placed_.size(); ++i)
        {
            const Placed& placed = placed_[i];
            const Mark& mark = marks_[placed.index];
            const float height = HasTip(blips_[placed.index]) ? map_icons::kSignHeight * mark.grown : 0.0f;
            const float distance = std::hypot(cursor.x - placed.place.x, cursor.y - (placed.place.y - height));
            const float reach = std::lerp(kSquareReach, kIconReach, mark.grown) * blips_[placed.index].size;
            if (mark.shown && mark.opacity > 0.5f && distance < reach && distance < nearest)
            {
                nearest = distance;
                found = i;
            }
        }
        return found;
    }

    MapMarks::Target MapMarks::TargetOf(const Placed& placed, float size) const
    {
        const Blip& blip = blips_[placed.index];
        const float height = HasTip(blip) ? map_icons::kSignHeight * size : 0.0f;
        return {&blip, {placed.place.x, placed.place.y - height}};
    }

    std::optional<MapMarks::Target> MapMarks::Pointed() const
    {
        return pointed_ ? std::optional(TargetOf(placed_[*pointed_], kPointedSize)) : std::nullopt;
    }

    std::optional<MapMarks::Target> MapMarks::At(float x, float y) const
    {
        const auto found = std::ranges::find_if(placed_, [&](const Placed& placed)
                                                { return marks_[placed.index].shown &&
                                                         std::abs(blips_[placed.index].x - x) < 1.0f &&
                                                         std::abs(blips_[placed.index].y - y) < 1.0f; });
        if (found == placed_.end())
        {
            return std::nullopt;
        }
        const bool pointed = pointed_ && found == placed_.begin() + static_cast<std::ptrdiff_t>(*pointed_);
        return TargetOf(*found, pointed ? kPointedSize : marks_[found->index].grown);
    }

    void MapMarks::AddAreas(std::vector<render::Rect>& areas) const
    {
        for (const Placed& placed : placed_)
        {
            const Mark& mark = marks_[placed.index];
            if (mark.shown && mark.icon && !blips_[placed.index].IsSmall()) // names may cover the small ones
            {
                areas.push_back(AreaOf(placed));
            }
        }
    }

    void MapMarks::Draw(render::Painter& painter, bool still) const
    {
        static std::vector<Icon> icons;
        icons.clear();
        for (const Placed& placed : placed_)
        {
            const Blip& blip = blips_[placed.index];
            const Mark& mark = marks_[placed.index];
            if (mark.grown < 1.0f && mark.aside == 0)
            {
                icons.push_back({placed.place, Shape::SmallSquare, kSquareColor, map_icons::kNoSign, 1.0f,
                                 (1.0f - mark.grown) * mark.opacity});
            }
            if (mark.grown > 0.0f)
            {
                icons.push_back({placed.place, blip.shape, blip.color, blip.sprite,
                                 std::lerp(0.4f, 1.0f, mark.grown) * blip.size,
                                 std::min(mark.grown * 2.0f, 1.0f) * mark.opacity});
            }
        }
        if (pointed_)
        {
            // Pointing at a small square shows what it is.
            const Placed& placed = placed_[*pointed_];
            const Blip& blip = blips_[placed.index];
            icons.push_back({placed.place, blip.shape, blip.color, blip.sprite, kPointedSize * blip.size});
        }
        map_icons::Draw(painter, icons, still);
    }
}
