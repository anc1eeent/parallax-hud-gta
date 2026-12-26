#include "games/sa/map/MapView.h"

#include <array>
#include <cmath>
#include <numbers>
#include <string_view>

#include "core/render/Color.h"
#include "games/sa/Fonts.h"
#include "games/sa/Localization.h"

namespace parallax::sa::map_screen
{
    namespace
    {
        using localization::Text;
        using localization::Tr;
        using render::Color;
        using render::Painter;
        using render::Rect;
        using render::TextAlign;
        using render::TextStyle;
        using render::Vec2;

        constexpr Color kWhite = render::colors::kWhite;
        constexpr Color kDark = widgets::kInk;
        constexpr Color kGold = Color::FromHex(0xF2C744);
        constexpr Color kPlaceFill = Color::FromHex(0x2C6636);
        constexpr Color kWaypoint = Color::FromHex(0xD8343F);

        // Layout in virtual units (1920x1080 reference), after GTA 6's proportions.
        constexpr float kSideMargin = 52.0f;
        constexpr float kTimeSize = 28.0f;
        constexpr float kTitleSize = 42.0f;
        constexpr float kTitleLineTop = 84.0f;
        constexpr float kMoneyTop = 146.0f;
        constexpr float kMoneySize = 42.0f;

        constexpr float kPlaceHeight = 42.0f;
        constexpr float kPlaceBottom = 44.0f; // from the bottom of the screen
        constexpr float kPlacePadding = 18.0f;
        constexpr float kPlaceSize = 27.0f;

        constexpr float kPromptRight = 58.0f;
        constexpr float kPromptBottom = 38.0f;
        constexpr float kPromptPitch = 54.0f;
        constexpr float kPromptSize = 32.0f;
        constexpr float kPromptGap = 12.0f;

        constexpr float kRingRadius = 27.0f;
        constexpr float kPlayerRadius = 17.0f;
        // The pin of the waypoint: a disk above the place, which runs down to a tip.
        constexpr float kPinRadius = 18.0f;
        constexpr float kPinHeight = 36.0f; // from the tip to the center of the disk

        // Text right on the map, which is light in some places and dark in others: white with a dark outline.
        void DrawOutlined(Painter& painter, Vec2 position, std::string_view text, TextStyle style, TextAlign align)
        {
            constexpr float kReach = 2.2f;
            constexpr float kSlanted = 0.7f;
            constexpr std::array<Vec2, 8> kWays{{{-1.0f, 0.0f}, {1.0f, 0.0f}, {0.0f, -1.0f}, {0.0f, 1.0f},
                                                 {-kSlanted, -kSlanted}, {kSlanted, -kSlanted}, {-kSlanted, kSlanted},
                                                 {kSlanted, kSlanted}}};
            const Color color = style.color;
            style.color = kDark.WithAlpha(235);
            for (const Vec2 way : kWays)
            {
                painter.DrawString({position.x + way.x * kReach, position.y + way.y * kReach}, text, style, align);
            }
            style.color = color;
            painter.DrawString(position, text, style, align);
        }

        void DrawBar(Painter& painter, const View& view)
        {
            static constexpr Text kTitle{"MAP", "CARTE", "KARTE", "MAPPA", "MAPA"};

            const float width = painter.GetCanvas().Width();
            painter.FillRect({0.0f, 0.0f, width, kBarHeight}, kDark.WithAlpha(228));
            painter.FillRect({0.0f, kBarHeight - 2.0f, width, kBarHeight}, kWhite.WithAlpha(26));

            const Rect row{kSideMargin, 22.0f, width - kSideMargin, 78.0f};
            painter.DrawStringInRect(row, view.time, {fonts::Text(), kTimeSize, kWhite, 0.0f}, TextAlign::Left);

            const TextStyle title{fonts::Heading(), kTitleSize, kGold, 0.03f};
            painter.DrawStringInRect(row, Tr(kTitle), title);
            const float half = painter.MeasureString(Tr(kTitle), title) * 0.5f;
            painter.FillRect({width * 0.5f - half, kTitleLineTop, width * 0.5f + half, kTitleLineTop + 3.0f}, kGold);

            DrawOutlined(painter, {width - kPromptRight, kMoneyTop}, view.money,
                         {fonts::HeadingBold(), kMoneySize, kWhite, 0.03f}, TextAlign::Right);
        }

        void DrawPlace(Painter& painter, std::string_view place)
        {
            if (place.empty())
            {
                return;
            }
            const TextStyle style{fonts::TextMedium(), kPlaceSize, kWhite, 0.0f};
            const float width = painter.MeasureString(place, style) + kPlacePadding * 2.0f;
            const Rect box = painter.GetCanvas().Place(render::Anchor::BottomLeft, {kSideMargin, -kPlaceBottom},
                                                       {width, kPlaceHeight});
            painter.FillRoundedRect(box, 6.0f, kPlaceFill);
            painter.DrawStringInRect(box, place, style);
        }

        void DrawPromptColumn(Painter& painter, std::span<const widgets::Prompt> prompts)
        {
            const float right = painter.GetCanvas().Width() - kPromptRight;
            float centerY = painter.GetCanvas().Height() - kPromptBottom - widgets::kKeyHeight * 0.5f;
            const TextStyle style{fonts::Heading(), kPromptSize, kWhite, 0.04f};
            const float capHeight = style.font ? style.font->CapHeight(style.size) : 0.0f;
            for (auto prompt = prompts.rbegin(); prompt != prompts.rend(); ++prompt)
            {
                const float keyWidth = prompt->key ? widgets::DrawKey(painter, right, centerY, prompt->key, 1.0f) : 0.0f;
                DrawOutlined(painter, {right - keyWidth - kPromptGap, centerY - capHeight * 0.5f}, Tr(prompt->label), style,
                             TextAlign::Right);
                centerY -= kPromptPitch;
            }
        }

        // The ring that points at a place: four arcs, open at the corners.
        void DrawCursor(Painter& painter, Vec2 center)
        {
            constexpr float kQuarter = std::numbers::pi_v<float> * 0.5f;
            constexpr float kHalfArc = 0.52f;
            for (int i = 0; i < 4; ++i)
            {
                const float middle = kQuarter * static_cast<float>(i);
                painter.StrokeArc(center, kRingRadius, 8.0f, middle - kHalfArc - 0.07f, middle + kHalfArc + 0.07f,
                                  kDark.WithAlpha(150));
                painter.StrokeArc(center, kRingRadius, 4.0f, middle - kHalfArc, middle + kHalfArc, kWhite);
            }
        }

        void FillDisk(Painter& painter, Vec2 center, float radius, Color color)
        {
            painter.FillRoundedRect({center.x - radius, center.y - radius, center.x + radius, center.y + radius}, radius,
                                    color);
        }

        // The outline goes from the tip along a straight side to the disk, around it and back.
        void FillPin(Painter& painter, Vec2 center, float radius, float tip, Color color)
        {
            constexpr int kPoints = 24;
            std::array<Vec2, kPoints + 1> outline;
            outline[0] = {center.x, center.y + tip};
            // The sides touch the disk this far from its lowest point.
            const float side = std::acos(radius / tip);
            const float sweep = 2.0f * (std::numbers::pi_v<float> - side);
            for (int i = 0; i < kPoints; ++i)
            {
                const float angle = side + sweep * static_cast<float>(i) / (kPoints - 1); // from straight down
                outline[i + 1] = {center.x - std::sin(angle) * radius, center.y + std::cos(angle) * radius};
            }
            painter.FillPolygon(outline, color);
        }

        void DrawWaypoint(Painter& painter, Vec2 place)
        {
            const Vec2 center{place.x, place.y - kPinHeight};
            FillPin(painter, center, kPinRadius + 3.0f, kPinHeight + 5.0f, kWhite);
            FillPin(painter, center, kPinRadius, kPinHeight, kWaypoint);
            FillDisk(painter, center, 6.5f, kWhite);
        }

        // A point given for a shape that looks to the top, turned and moved to its place.
        Vec2 Turned(Vec2 point, const PlayerMark& mark)
        {
            const float sine = std::sin(mark.angle);
            const float cosine = std::cos(mark.angle);
            return {mark.position.x + point.x * cosine - point.y * sine, mark.position.y + point.x * sine + point.y * cosine};
        }

        void DrawPlayer(Painter& painter, const PlayerMark& mark)
        {
            FillDisk(painter, mark.position, kPlayerRadius + 2.0f, kWhite);
            FillDisk(painter, mark.position, kPlayerRadius, kDark);
            const std::array<Vec2, 4> arrow{Turned({0.0f, -11.0f}, mark), Turned({8.5f, 9.0f}, mark), Turned({0.0f, 4.5f}, mark),
                                            Turned({-8.5f, 9.0f}, mark)};
            painter.FillPolygon(arrow, kWhite);
        }
    }

    bool IsOnWaypoint(Vec2 cursor, Vec2 waypoint)
    {
        const float x = cursor.x - waypoint.x;
        const float y = cursor.y - waypoint.y;
        return std::abs(x) <= kPinRadius && y >= -kPinHeight - kPinRadius && y <= kPinRadius * 0.5f;
    }

    void Draw(Painter& painter, const View& view)
    {
        if (view.player)
        {
            DrawPlayer(painter, *view.player);
        }
        if (view.waypoint)
        {
            DrawWaypoint(painter, *view.waypoint);
        }
        DrawBar(painter, view);
        DrawPlace(painter, view.place);
        DrawPromptColumn(painter, view.prompts);
        DrawCursor(painter, view.cursor); // over everything, so the mouse never gets lost
    }
}
