#include "games/sa/map/MapNames.h"

#include <algorithm>
#include <array>
#include <cmath>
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

        // Counties give way to districts between these distances of the camera, in meters.
        constexpr float kCountiesFrom = 4000.0f;
        constexpr float kDistrictsUntil = 4600.0f;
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

        // Where a name goes if its own place is taken: that many of its heights up or down.
        constexpr std::array kSlots{0.0f, -1.7f, 1.7f, -3.2f, 3.2f};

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

        bool Overlap(const Rect& a, const Rect& b)
        {
            return a.left < b.right && b.left < a.right && a.top < b.bottom && b.top < a.bottom;
        }
    }

    void MapNames::Read(std::span<const District> districts, const map::HeightGrid& ground)
    {
        names_.clear();
        for (const District& district : districts)
        {
            if (district.kind == Kind::State || district.name.empty())
            {
                continue;
            }
            const std::string text = district.kind == Kind::County ? localization::Upper(district.name) : district.name;
            names_.push_back({&district, text, ground.At(district.middleX, district.middleY)});
        }
        std::ranges::stable_sort(names_, std::ranges::greater{}, [](const Name& name) { return name.district->size; });
        scale_ = 0.0f;
        fresh_ = true;
    }

    void MapNames::Update(const Projection& projection, const Painter& painter, std::span<const Rect> taken, float seconds)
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
        const auto hasRoom = [&](const Rect& area)
        {
            return area.left >= screen.left && area.right <= screen.right && area.top >= screen.top &&
                   area.bottom <= screen.bottom &&
                   std::ranges::none_of(full, [&](const Rect& other) { return Overlap(area, other); });
        };
        for (Name& name : names_)
        {
            const District& district = *name.district;
            const bool county = district.kind == Kind::County;
            const bool wanted = county ? distance > kCountiesFrom
                                       : distance < kDistrictsUntil &&
                                             std::sqrt(district.size) * unitsPerMeter * kOverhang > name.half.x * 2.0f;
            const std::optional<Vec2> place =
                projection.Place(district.middleX, district.middleY, name.height, name.half.x);
            bool shown = false;
            if (wanted && place)
            {
                const float gap = name.shown ? kGapToStay : kGapToAppear;
                const auto fits = [&](int slot)
                {
                    const float aside = kSlots[static_cast<std::size_t>(slot)] * name.half.y * 2.0f;
                    return hasRoom(Around({place->x, place->y + aside}, name.half, gap));
                };
                // It stays where it is as long as it can.
                if (name.shown && fits(name.slot))
                {
                    shown = true;
                }
                for (int slot = 0; !shown && slot < static_cast<int>(kSlots.size()); ++slot)
                {
                    if (fits(slot))
                    {
                        name.slot = slot;
                        shown = true;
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
