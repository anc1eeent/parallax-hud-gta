#include "games/sa/map/MapNames.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <optional>
#include <string>

#include "core/render/Color.h"
#include "games/sa/Fonts.h"
#include "games/sa/Localization.h"

namespace parallax::sa
{
    namespace
    {
        using render::Color;
        using render::Painter;
        using render::Rect;
        using render::TextOutline;
        using render::TextStyle;
        using render::Vec2;
        using Kind = District::Kind;

        // A district larger than this, in square meters, has larger letters.
        constexpr float kLarge = 0.3e6f;
        // The text may be this much wider than its district.
        constexpr float kOverhang = 1.5f;

        constexpr float kFadeSeconds = 0.2f;
        constexpr float kStepAsidePace = 12.0f; // per second

        // Names keep this distance from everything else. One that is shown already needs less, so that it doesn't
        // come and go while the map moves.
        constexpr float kGapToAppear = 12.0f;
        constexpr float kGapToStay = 2.0f;

        // Where a name goes if its own place is taken: that many of its heights up or down. The last ones are only for
        // counties among many icons.
        constexpr std::array kSlots{0.0f, -1.7f, 1.7f, -3.2f, 3.2f, -0.85f, 0.85f, -2.45f, 2.45f};
        constexpr int kUsualSlots = 5;

        // A county that has no room lies under the icons that cover the least of it. A place one height away has to save
        // this share of the name, and a new place that much more than the old one.
        constexpr float kCostOfHeight = 0.02f;
        constexpr float kCostOfMoving = 0.05f;

        constexpr Color kDark = Color::FromHex(0x23263A);

        struct Look
        {
            TextStyle style;
            TextOutline outline;
        };

        Look LookOf(const District& district)
        {
            switch (district.kind)
            {
            case Kind::State:
            case Kind::County:
                return {{fonts::HeadingBold(), 62.0f, Color::FromHex(0xE4E0EE), 0.04f}, {kDark.WithAlpha(140), 2.4f}};
            case Kind::Water:
                return {{fonts::TextMedium(), 26.0f, Color::FromHex(0xBFE7F7), 0.0f}, {Color::FromHex(0x1D4F74).WithAlpha(170), 1.8f}};
            case Kind::Land:
                break;
            }
            return {{fonts::TextBold(), district.size > kLarge ? 40.0f : 32.0f, Color::FromHex(0xF1F3F4), 0.0f},
                    {kDark.WithAlpha(215), 2.2f}};
        }

        Rect Around(Vec2 center, Vec2 half, float gap)
        {
            return {center.x - half.x - gap, center.y - half.y - gap, center.x + half.x + gap, center.y + half.y + gap};
        }

        // The share of an area that lies under others.
        float Covered(const Rect& area, std::span<const Rect> others)
        {
            float sum = 0.0f;
            for (const Rect& other : others)
            {
                const float width = std::min(area.right, other.right) - std::max(area.left, other.left);
                const float height = std::min(area.bottom, other.bottom) - std::max(area.top, other.top);
                sum += std::max(width, 0.0f) * std::max(height, 0.0f);
            }
            return sum / std::max((area.right - area.left) * (area.bottom - area.top), 1.0f);
        }

        bool Overlap(const Rect& a, const Rect& b)
        {
            return a.left < b.right && b.left < a.right && a.top < b.bottom && b.top < a.bottom;
        }
    }

    void MapNames::Read(std::span<const District> districts, const map::HeightGrid& ground, const Fog& fog)
    {
        names_.clear();
        for (const District& district : districts)
        {
            if (district.kind == Kind::State || district.name.empty() || fog.Hides(district.middleX, district.middleY))
            {
                continue;
            }
            const std::string text =
                district.kind == Kind::County ? localization::Capitals(district.name) : district.name;
            names_.push_back({&district, text, ground.At(district.middleX, district.middleY)});
        }
        std::ranges::stable_sort(names_, std::ranges::greater{}, [](const Name& name) { return name.district->size; });
        scale_ = 0.0f;
        fresh_ = true;
    }

    void MapNames::Update(const Projection& projection, const Painter& painter, std::span<const Rect> taken,
                          std::span<const Rect> icons, float seconds)
    {
        const render::Canvas& canvas = painter.GetCanvas();
        if (scale_ != canvas.Scale())
        {
            scale_ = canvas.Scale();
            for (Name& name : names_)
            {
                const TextStyle style = LookOf(*name.district).style;
                name.half = {painter.MeasureString(name.text, style) * 0.5f,
                             style.font ? style.font->CapHeight(style.size) * 0.5f : 0.0f};
            }
        }

        const Rect screen{0.0f, 0.0f, canvas.Width(), canvas.Height()};
        const float distance = projection.Distance();
        const float unitsPerMeter = projection.UnitsPerMeter();
        const float step = fresh_ ? 1.0f : seconds / kFadeSeconds;
        const float pace = fresh_ ? 1.0f : 1.0f - std::exp(-seconds * kStepAsidePace);
        fresh_ = false;

        static std::vector<Rect> full;
        full.assign(taken.begin(), taken.end());
        const auto isAmong = [](const Rect& area, std::span<const Rect> others)
        { return std::ranges::any_of(others, [&](const Rect& other) { return Overlap(area, other); }); };
        const auto hasRoomUnderIcons = [&](const Rect& area)
        {
            return area.left >= screen.left && area.right <= screen.right && area.top >= screen.top &&
                   area.bottom <= screen.bottom && !isAmong(area, full);
        };
        for (Name& name : names_)
        {
            const District& district = *name.district;
            const bool county = district.kind == Kind::County;
            const bool wanted = county ? distance > kCountiesFrom
                                       : distance <= kCountiesFrom &&
                                             std::sqrt(district.size) * unitsPerMeter * kOverhang > name.half.x * 2.0f;
            const std::optional<Vec2> place =
                projection.Place(district.middleX, district.middleY, name.height, name.half.x);
            bool shown = false;
            if (wanted && place)
            {
                const auto areaAt = [&](int slot, float gap)
                {
                    const float aside = kSlots[static_cast<std::size_t>(slot)] * name.half.y * 2.0f;
                    return Around({place->x, place->y + aside}, name.half, gap);
                };
                const auto fits = [&](int slot, float gap)
                {
                    const Rect area = areaAt(slot, gap);
                    return hasRoomUnderIcons(area) && !isAmong(area, icons);
                };
                // It stays where it is as long as it can.
                if (name.shown && fits(name.slot, kGapToStay))
                {
                    shown = true;
                }
                const float gap = name.shown && !county ? kGapToStay : kGapToAppear;
                for (int slot = 0; !shown && slot < kUsualSlots; ++slot)
                {
                    if (fits(slot, gap))
                    {
                        name.slot = slot;
                        shown = true;
                    }
                }
                // A district does without its name then, but a city or a county never does.
                if (!shown && county)
                {
                    const int old = name.shown ? name.slot : -1;
                    float lowest = std::numeric_limits<float>::max();
                    for (int slot = 0; slot < static_cast<int>(kSlots.size()); ++slot)
                    {
                        const Rect area = areaAt(slot, kGapToStay);
                        const float cost = Covered(area, icons) +
                                           std::abs(kSlots[static_cast<std::size_t>(slot)]) * kCostOfHeight +
                                           (slot == old ? 0.0f : kCostOfMoving);
                        if (cost < lowest && hasRoomUnderIcons(area))
                        {
                            lowest = cost;
                            name.slot = slot;
                            shown = true;
                        }
                    }
                }
            }
            const float aside = kSlots[static_cast<std::size_t>(name.slot)] * name.half.y * 2.0f;
            if (shown)
            {
                full.push_back(Around({place->x, place->y + aside}, name.half, 0.0f));
            }
            // A name that has just appeared is at its place at once.
            name.aside = name.opacity > 0.0f ? std::lerp(name.aside, aside, pace) : aside;
            name.shown = shown;
            name.opacity = place ? std::clamp(name.opacity + (shown ? step : -step), 0.0f, 1.0f) : 0.0f;
            if (place)
            {
                name.center = {place->x, place->y + name.aside};
            }
        }
    }

    void MapNames::Draw(Painter& painter) const
    {
        for (const Name& name : names_)
        {
            if (name.opacity <= 0.0f)
            {
                continue;
            }
            Look look = LookOf(*name.district);
            look.style.color = look.style.color.Faded(name.opacity);
            look.outline.color = look.outline.color.Faded(name.opacity);
            painter.DrawOutlinedString({name.center.x, name.center.y - name.half.y}, name.text, look.style, look.outline,
                                       render::TextAlign::Center);
        }
    }
}
