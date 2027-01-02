#include "games/sa/hud/HudView.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <string>

#include "core/render/Color.h"
#include "games/sa/Fonts.h"
#include "games/sa/map/MapIcons.h"

namespace parallax::sa::hud
{
    namespace
    {
        using render::Color;
        using render::Painter;
        using render::Rect;
        using render::TextAlign;
        using render::TextOutline;
        using render::TextStyle;
        using render::Vec2;

        constexpr Color kWhite = render::colors::kWhite;
        constexpr Color kGold = Color::FromHex(0xF2C744);
        constexpr Color kMoney = Color::FromHex(0xC6F29A);
        constexpr Color kPale = Color::FromHex(0xD5DDCF);
        constexpr Color kAlarm = Color::FromHex(0xFF3B30);

        // Layout in virtual units (1920x1080 reference).
        constexpr float kBarsTop = 51.0f;
        constexpr float kBarPitch = 45.0f;
        constexpr float kDisk = 33.0f;
        constexpr float kDiskGap = 12.0f;
        constexpr float kBarWidth = 255.0f;
        constexpr float kBarHeight = 13.5f;
        constexpr std::uint8_t kGlassAlpha = 178;

        constexpr float kColumnTop = 48.0f;
        constexpr int kMostStars = 6;
        constexpr float kStar = 39.0f;
        constexpr float kStarGap = 4.5f;
        constexpr float kStarsHeight = kStar + 21.0f;
        constexpr float kWeaponWidth = 104.0f;
        constexpr float kWeaponHeight = 128.0f;
        constexpr float kAmmoSize = 42.0f;
        constexpr float kMoneySize = 45.0f;
        constexpr float kTimeSize = 30.0f;
        constexpr float kLineGap = 18.0f;

        constexpr float kPi = std::numbers::pi_v<float>;

        TextOutline Outline(float opacity)
        {
            return {kGlass.WithAlpha(225).Faded(opacity), 1.8f};
        }

        // --- Bars -----------------------------------------------------------------------------------

        Color ColorOf(BarKind kind)
        {
            switch (kind)
            {
            case BarKind::Health:
                return Color::FromHex(0xE4576E);
            case BarKind::Armor:
                return Color::FromHex(0x7CC0EA);
            case BarKind::Stamina:
                return Color::FromHex(0xA6DB72);
            default:
                return Color::FromHex(0x8FE6E3);
            }
        }

        // The map's own signs for a heart and a shield, a flash and bubbles.
        void DrawSign(Painter& painter, Vec2 center, BarKind kind, Color color)
        {
            constexpr int kHeart = 21;  // RADAR_SPRITE_GIRLFRIEND
            constexpr int kShield = 30; // RADAR_SPRITE_POLICE
            switch (kind)
            {
            case BarKind::Health:
                map_icons::DrawSign(painter, center, kHeart, 0.86f, color);
                break;
            case BarKind::Armor:
                map_icons::DrawSign(painter, center, kShield, 0.86f, color);
                break;
            case BarKind::Stamina:
            {
                const auto at = [&](float x, float y) { return Vec2{center.x + x, center.y + y}; };
                painter.FillPolygon(std::array{at(2.4f, -10.0f), at(-6.0f, 1.6f), at(1.4f, 1.6f)}, color);
                painter.FillPolygon(std::array{at(-2.4f, 10.0f), at(6.0f, -1.6f), at(-1.4f, -1.6f)}, color);
                break;
            }
            default:
                painter.StrokeArc({center.x - 2.2f, center.y + 1.8f}, 5.6f, 2.2f, 0.0f, 2.0f * kPi, color);
                painter.StrokeArc({center.x + 5.4f, center.y - 5.4f}, 2.6f, 1.9f, 0.0f, 2.0f * kPi, color);
                break;
            }
        }

        void DrawBar(Painter& painter, float top, const Bar& bar)
        {
            const Color glass = kGlass.WithAlpha(kGlassAlpha).Faded(bar.opacity);
            const Color color = (bar.alarm ? kAlarm : ColorOf(bar.kind)).Faded(bar.opacity);
            const Rect disk = Rect::FromSize(kSideMargin, top, kDisk, kDisk);
            painter.FillRoundedRect(disk, kDisk * 0.5f, glass);
            DrawSign(painter, {disk.left + kDisk * 0.5f, disk.top + kDisk * 0.5f}, bar.kind, color);

            const Rect track = Rect::FromSize(disk.right + kDiskGap, top + (kDisk - kBarHeight) * 0.5f, kBarWidth, kBarHeight);
            painter.FillRoundedRect(track, 3.0f, glass);
            if (bar.share > 0.0f)
            {
                Rect fill = track.Inset(2.0f);
                fill.right = fill.left + std::max(fill.Width() * std::min(bar.share, 1.0f), 2.0f);
                painter.FillRoundedRect(fill, 2.0f, color);
            }
        }

        void DrawBars(Painter& painter, const View& view)
        {
            float height = 0.0f;
            for (const Bar& bar : view.bars)
            {
                height += kBarPitch * bar.opacity;
            }
            float top = view.barsBottom ? *view.barsBottom - height : kBarsTop;
            for (const Bar& bar : view.bars)
            {
                if (bar.opacity > 0.0f)
                {
                    DrawBar(painter, top, bar);
                    top += kBarPitch * bar.opacity;
                }
            }
        }

        // --- The column at the right ----------------------------------------------------------------

        void FillStar(Painter& painter, Vec2 center, float radius, Color color)
        {
            std::array<Vec2, 10> corners;
            for (std::size_t i = 0; i < corners.size(); ++i)
            {
                const float reach = i % 2 == 0 ? radius : radius * 0.47f;
                const float angle = kPi * 0.2f * static_cast<float>(i); // clockwise from the top
                corners[i] = {center.x + std::sin(angle) * reach, center.y - std::cos(angle) * reach};
            }
            painter.FillPolygon(corners, color);
        }

        void DrawStars(Painter& painter, float right, float top, const View& view)
        {
            const float opacity = view.starsOpacity;
            for (int i = 0; i < kMostStars; ++i)
            {
                // The first star is the one at the right, as in the stock HUD.
                const Vec2 center{right - kStar * 0.5f - static_cast<float>(i) * (kStar + kStarGap), top + kStar * 0.5f};
                const float radius = kStar * 0.5f;
                const bool lit = i < view.stars && !view.starsFlash;
                if (lit)
                {
                    FillStar(painter, center, radius + 2.4f, kGlass.WithAlpha(235).Faded(opacity));
                    FillStar(painter, center, radius, kGold.Faded(opacity));
                }
                else
                {
                    FillStar(painter, center, radius + 1.0f, kWhite.WithAlpha(150).Faded(opacity));
                    FillStar(painter, center, radius - 1.6f, kGlass.WithAlpha(215).Faded(opacity));
                }
            }
        }

        // Returns how high it is.
        float DrawWeapon(Painter& painter, float right, float top, const View& view)
        {
            const Values& values = *view.values;
            const float opacity = view.weaponOpacity;
            painter.DrawRaster(Rect::FromSize(right - kWeaponWidth, top, kWeaponWidth, kWeaponHeight), values.weaponPicture,
                                kWhite.Faded(opacity));
            float height = kWeaponHeight + 9.0f;
            if (!values.reserve)
            {
                return height;
            }
            // "17 136": what is in the magazine in white, what is left in gray.
            const TextStyle magazine{fonts::HeadingBold(), kAmmoSize, kWhite.Faded(opacity), 0.02f};
            const TextStyle reserve{fonts::Heading(), kAmmoSize * 0.8f, kPale.Faded(opacity), 0.02f};
            const std::string left = std::to_string(*values.reserve);
            const float capTop = top + height;
            const auto capHeight = [](const TextStyle& style)
            { return style.font ? style.font->CapHeight(style.size) : 0.0f; };
            if (values.magazine)
            {
                painter.DrawOutlinedString({right, capTop + capHeight(magazine) - capHeight(reserve)}, left, reserve,
                                           Outline(opacity), TextAlign::Right);
                painter.DrawOutlinedString({right - painter.MeasureString(left, reserve) - 12.0f, capTop},
                                           std::to_string(*values.magazine), magazine, Outline(opacity), TextAlign::Right);
            }
            else
            {
                painter.DrawOutlinedString({right, capTop}, left, magazine, Outline(opacity), TextAlign::Right);
            }
            height += capHeight(magazine) + kLineGap;
            return height;
        }

        float DrawLine(Painter& painter, float right, float top, const std::string& text, const TextStyle& style, float opacity)
        {
            painter.DrawOutlinedString({right, top}, text, style, Outline(opacity), TextAlign::Right);
            return (style.font ? style.font->CapHeight(style.size) : 0.0f) + kLineGap;
        }

        void DrawColumn(Painter& painter, const View& view)
        {
            const float right = painter.GetCanvas().Width() - kSideMargin;
            float top = kColumnTop;
            if (view.starsOpacity > 0.0f)
            {
                DrawStars(painter, right, top, view);
                top += kStarsHeight * view.starsOpacity;
            }
            if (view.weaponOpacity > 0.0f && view.values)
            {
                top += DrawWeapon(painter, right, top, view) * view.weaponOpacity;
            }
            if (view.moneyOpacity > 0.0f)
            {
                const TextStyle style{fonts::HeadingBold(), kMoneySize, kMoney.Faded(view.moneyOpacity), 0.02f};
                top += DrawLine(painter, right, top, view.money, style, view.moneyOpacity) * view.moneyOpacity;
            }
            if (view.timeOpacity > 0.0f)
            {
                const TextStyle style{fonts::HeadingBold(), kTimeSize, kWhite.Faded(view.timeOpacity), 0.03f};
                DrawLine(painter, right, top, view.time, style, view.timeOpacity);
            }
        }
    }

    void Draw(Painter& painter, const View& view)
    {
        DrawBars(painter, view);
        DrawColumn(painter, view);
    }
}
