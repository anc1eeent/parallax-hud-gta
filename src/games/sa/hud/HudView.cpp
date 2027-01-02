#include "games/sa/hud/HudView.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <string>

#include "core/render/Color.h"
#include "games/sa/Fonts.h"
#include "games/sa/hud/WeaponIcons.h"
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
        constexpr Color kGold = Color::FromHex(0xF4C84A);
        constexpr Color kMoney = Color::FromHex(0x8CDE78);
        constexpr Color kPale = Color::FromHex(0xB2BAB6);
        constexpr Color kAlarm = Color::FromHex(0xFF3B30);

        // Layout in virtual units (1920x1080 reference).
        constexpr float kTop = 27.5f;
        constexpr float kDisk = 27.0f;
        constexpr float kDiskGap = 8.0f;
        constexpr float kBarPitch = 36.0f;
        constexpr float kBarWidth = 216.0f;
        constexpr float kBarHeight = 13.0f;
        constexpr float kSign = 0.62f;
        constexpr float kNotch = 0.25f; // a mark at a quarter of the health
        constexpr std::uint8_t kGlassAlpha = 200;

        constexpr int kMostStars = 6;
        constexpr float kStarRadius = 14.4f;
        constexpr float kStarPitch = 37.0f;
        constexpr float kStarsHeight = 46.0f;
        constexpr float kStockWidth = 78.0f; // of the game's own picture
        constexpr float kStockHeight = 96.0f;
        constexpr float kNumberSize = 36.0f;
        constexpr float kNumberGap = 11.0f;
        constexpr float kTimeSize = 30.0f;
        constexpr float kLineGap = 12.0f;

        constexpr float kPi = std::numbers::pi_v<float>;

        TextOutline Outline(float opacity)
        {
            return {kGlass.WithAlpha(225).Faded(opacity), 1.4f};
        }

        float CapHeight(const TextStyle& style)
        {
            return style.font ? style.font->CapHeight(style.size) : 0.0f;
        }

        void FillDisk(Painter& painter, Vec2 center, float radius, Color color)
        {
            painter.FillRoundedRect({center.x - radius, center.y - radius, center.x + radius, center.y + radius}, radius, color);
        }

        // --- Bars -----------------------------------------------------------------------------------

        Color ColorOf(BarKind kind)
        {
            switch (kind)
            {
            case BarKind::Health:
                return Color::FromHex(0xF08A96);
            case BarKind::Armor:
                return Color::FromHex(0x86BEE8);
            case BarKind::Stamina:
                return Color::FromHex(0x96D66E);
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
                map_icons::DrawSign(painter, center, kHeart, kSign, color);
                break;
            case BarKind::Armor:
                map_icons::DrawSign(painter, center, kShield, kSign, color);
                break;
            case BarKind::Stamina:
            {
                const auto at = [&](float x, float y) { return Vec2{center.x + x, center.y + y}; };
                painter.FillPolygon(std::array{at(1.9f, -7.6f), at(-5.2f, 1.4f), at(1.2f, 1.4f)}, color);
                painter.FillPolygon(std::array{at(-1.9f, 7.6f), at(5.2f, -1.4f), at(-1.2f, -1.4f)}, color);
                break;
            }
            default:
                painter.StrokeArc({center.x - 1.8f, center.y + 1.5f}, 4.6f, 1.9f, 0.0f, 2.0f * kPi, color);
                painter.StrokeArc({center.x + 4.4f, center.y - 4.4f}, 2.1f, 1.6f, 0.0f, 2.0f * kPi, color);
                break;
            }
        }

        void DrawBar(Painter& painter, float top, const Bar& bar)
        {
            const Color color = bar.alarm ? kAlarm : ColorOf(bar.kind);
            const Vec2 center{kSideMargin + kDisk * 0.5f, top + kDisk * 0.5f};
            FillDisk(painter, center, kDisk * 0.5f, kGlass.WithAlpha(kGlassAlpha).Faded(bar.opacity));
            DrawSign(painter, center, bar.kind, color.Faded(bar.opacity));

            const Rect track =
                Rect::FromSize(kSideMargin + kDisk + kDiskGap, center.y - kBarHeight * 0.5f, kBarWidth, kBarHeight);
            painter.FillRect(track.Inset(-1.0f), kGlass.WithAlpha(165).Faded(bar.opacity));
            painter.FillRect(track, Mix(kGlass, color, 0.42f).WithAlpha(150).Faded(bar.opacity));
            if (bar.share > 0.0f)
            {
                Rect fill = track;
                fill.right = fill.left + std::max(track.Width() * std::min(bar.share, 1.0f), 2.0f);
                painter.FillRect(fill, color.WithAlpha(245).Faded(bar.opacity));
            }
            if (bar.kind == BarKind::Health)
            {
                const float notch = track.left + track.Width() * kNotch;
                painter.FillRect({notch - 2.0f, track.top, notch + 2.0f, track.bottom}, kGlass.Faded(bar.opacity));
                painter.FillRect({notch - 1.0f, track.top, notch + 1.0f, track.bottom}, kWhite.Faded(bar.opacity));
            }
        }

        void DrawBars(Painter& painter, const View& view)
        {
            float height = 0.0f;
            for (const Bar& bar : view.bars)
            {
                height += kBarPitch * bar.opacity;
            }
            float top = view.barsBottom ? *view.barsBottom - height : kTop;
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
                const float reach = i % 2 == 0 ? radius : radius * 0.45f;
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
                const Vec2 center{right - kStarRadius - static_cast<float>(i) * kStarPitch, top + kStarRadius};
                if (i < view.stars && !view.starsFlash)
                {
                    FillStar(painter, center, kStarRadius + 2.8f, kGlass.WithAlpha(235).Faded(opacity));
                    FillStar(painter, center, kStarRadius, kGold.Faded(opacity));
                }
                else
                {
                    FillStar(painter, center, kStarRadius - 0.8f, kGlass.WithAlpha(125).Faded(opacity));
                }
            }
        }

        // Returns how high it is.
        float DrawWeapon(Painter& painter, float right, float top, const View& view)
        {
            const Values& values = *view.values;
            const float opacity = view.weaponOpacity;
            float height = 0.0f;
            if (values.reserve)
            {
                // "17 136": what is in the magazine in white, what is left in gray.
                const TextStyle white{fonts::HeadingBold(), kNumberSize, kWhite.Faded(opacity), 0.01f};
                const TextStyle gray{fonts::HeadingBold(), kNumberSize, kPale.Faded(opacity), 0.01f};
                const std::string left = std::to_string(*values.reserve);
                painter.DrawOutlinedString({right, top}, left, values.magazine ? gray : white, Outline(opacity),
                                           TextAlign::Right);
                if (values.magazine)
                {
                    painter.DrawOutlinedString({right - painter.MeasureString(left, gray) - kNumberGap, top},
                                               std::to_string(*values.magazine), white, Outline(opacity), TextAlign::Right);
                }
                height += CapHeight(white) + kLineGap;
            }
            if (const std::optional<float> picture =
                    weapon_icons::Draw(painter, right, top + height, values.weapon, opacity))
            {
                return height + *picture + kLineGap + 4.0f;
            }
            if (!values.weaponPicture)
            {
                return height;
            }
            painter.DrawRaster(Rect::FromSize(right - kStockWidth, top + height, kStockWidth, kStockHeight),
                               values.weaponPicture, kWhite.Faded(opacity));
            return height + kStockHeight + kLineGap;
        }

        // A green wallet, and the amount before it.
        float DrawMoney(Painter& painter, float right, float top, const View& view)
        {
            const float opacity = view.moneyOpacity;
            const Vec2 center{right - kDisk * 0.5f, top + kDisk * 0.5f};
            const Color glass = kGlass.WithAlpha(kGlassAlpha).Faded(opacity);
            const Color green = kMoney.Faded(opacity);
            FillDisk(painter, center, kDisk * 0.5f, glass);
            painter.FillRoundedRect({center.x - 7.5f, center.y - 5.5f, center.x + 7.0f, center.y + 6.0f}, 1.8f, green);
            painter.FillRoundedRect({center.x + 1.0f, center.y - 1.7f, center.x + 8.4f, center.y + 3.0f}, 1.6f,
                                    kGlass.Faded(opacity));
            FillDisk(painter, {center.x + 4.0f, center.y + 0.65f}, 1.3f, green);

            const TextStyle style{fonts::HeadingBold(), kNumberSize, kWhite.Faded(opacity), 0.01f};
            painter.DrawOutlinedString({right - kDisk - kDiskGap, top + (kDisk - CapHeight(style)) * 0.5f}, view.money, style,
                                       Outline(opacity), TextAlign::Right);
            return kDisk + kLineGap + 2.0f;
        }

        void DrawColumn(Painter& painter, const View& view)
        {
            const float right = painter.GetCanvas().Width() - kSideMargin;
            float top = kTop;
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
                top += DrawMoney(painter, right, top, view) * view.moneyOpacity;
            }
            if (view.timeOpacity > 0.0f)
            {
                const TextStyle style{fonts::HeadingBold(), kTimeSize, kWhite.Faded(view.timeOpacity), 0.02f};
                painter.DrawOutlinedString({right, top}, view.time, style, Outline(view.timeOpacity), TextAlign::Right);
            }
        }
    }

    void Draw(Painter& painter, const View& view)
    {
        DrawBars(painter, view);
        DrawColumn(painter, view);
    }
}
