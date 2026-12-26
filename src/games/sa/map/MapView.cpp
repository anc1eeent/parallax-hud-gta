#include "games/sa/map/MapView.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <string>
#include <utility>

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
        using render::TextOutline;
        using render::TextStyle;
        using render::Vec2;

        constexpr Color kWhite = render::colors::kWhite;
        constexpr Color kDark = widgets::kInk;
        constexpr Color kGold = Color::FromHex(0xF2C744);
        constexpr Color kPlaceFill = Color::FromHex(0x2C6636);
        constexpr Color kWaypoint = Color::FromHex(0x2FE3C6); // as the route: see MapOverlay.cpp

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
        constexpr float kWaypointRingRadius = 24.0f;

        constexpr float kCardDistance = 71.0f; // from the middle of the ring
        constexpr float kCardPadding = 22.0f;
        constexpr float kCardTitleSize = 36.0f;
        constexpr float kCardTextSize = 27.0f;
        constexpr float kCardGap = 19.0f;
        constexpr float kDistanceTop = 35.0f; // below the middle of the ring
        constexpr float kDistanceSize = 28.0f;

        constexpr float kPlayerRadius = 17.0f;
        // The pin of the waypoint: a disk above the place, which runs down to a tip.
        constexpr float kPinRadius = 15.0f;
        constexpr float kPinHeight = 29.0f; // from the tip to the center of the disk

        // Text right on the map, which is light in some places and dark in others.
        constexpr TextOutline kOutline{kDark.WithAlpha(235), 2.2f};

        void DrawBar(Painter& painter, const View& view)
        {
            static constexpr Text kTitle{"MAP", "CARTE", "KARTE", "MAPPA", "MAPA"};

            const float opacity = 1.0f - view.indexOpened;
            const float width = painter.GetCanvas().Width();
            painter.FillRect({0.0f, 0.0f, width, kBarHeight}, kDark.WithAlpha(228).Faded(opacity));
            painter.FillRect({0.0f, kBarHeight - 2.0f, width, kBarHeight}, kWhite.WithAlpha(26).Faded(opacity));

            const Rect row{kSideMargin, 22.0f, width - kSideMargin, 78.0f};
            painter.DrawStringInRect(row, view.time, {fonts::Text(), kTimeSize, kWhite.Faded(opacity), 0.0f}, TextAlign::Left);

            const TextStyle title{fonts::Heading(), kTitleSize, kGold.Faded(opacity), 0.03f};
            painter.DrawStringInRect(row, Tr(kTitle), title);
            const float half = painter.MeasureString(Tr(kTitle), title) * 0.5f;
            painter.FillRect({width * 0.5f - half, kTitleLineTop, width * 0.5f + half, kTitleLineTop + 3.0f},
                             kGold.Faded(opacity));

            painter.DrawOutlinedString({width - kPromptRight, kMoneyTop}, view.money,
                                       {fonts::HeadingBold(), kMoneySize, kWhite, 0.03f}, kOutline, TextAlign::Right);
        }

        void DrawPlace(Painter& painter, const View& view)
        {
            if (view.place.empty())
            {
                return;
            }
            const TextStyle style{fonts::TextMedium(), kPlaceSize, kWhite, 0.0f};
            const float width = painter.MeasureString(view.place, style) + kPlacePadding * 2.0f;
            const Rect box = painter.GetCanvas().Place(render::Anchor::BottomLeft,
                                                       {kSideMargin + view.indexWidth * view.indexOpened, -kPlaceBottom},
                                                       {width, kPlaceHeight});
            painter.FillRoundedRect(box, 6.0f, kPlaceFill);
            painter.DrawStringInRect(box, view.place, style);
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
                painter.DrawOutlinedString({right - keyWidth - kPromptGap, centerY - capHeight * 0.5f},
                                           Tr(prompt->label), style, kOutline, TextAlign::Right);
                centerY -= kPromptPitch;
            }
        }

        // The ring that points at a place: four arcs, open at the corners.
        void DrawRing(Painter& painter, Vec2 center, float radius, Color color)
        {
            constexpr float kQuarter = std::numbers::pi_v<float> * 0.5f;
            constexpr float kHalfArc = 0.52f;
            for (int i = 0; i < 4; ++i)
            {
                const float middle = kQuarter * static_cast<float>(i);
                painter.StrokeArc(center, radius, 8.0f, middle - kHalfArc - 0.07f, middle + kHalfArc + 0.07f,
                                  kDark.WithAlpha(150));
                painter.StrokeArc(center, radius, 4.0f, middle - kHalfArc, middle + kHalfArc, color);
            }
        }

        // A card beside the ring of the cursor: its texts and its place.
        struct CardLayout
        {
            TextStyle title{fonts::HeadingBold(), kCardTitleSize, kWhite, 0.02f};
            TextStyle text{fonts::Text(), kCardTextSize, Color::FromHex(0xDDE2DE), 0.0f};
            std::string caption;
            Vec2 captionAt;
            Vec2 textAt;
            Rect area;
        };

        CardLayout LayOutCard(const Painter& painter, Vec2 ring, const Card& card)
        {
            CardLayout layout;
            layout.caption = localization::Upper(card.title);
            const auto heightOf = [](const TextStyle& style) { return style.font ? style.font->CapHeight(style.size) : 0.0f; };
            const float titleHeight = heightOf(layout.title);
            const float width = std::max(painter.MeasureString(layout.caption, layout.title),
                                         painter.MeasureString(card.text, layout.text)) +
                                kCardPadding * 2.0f;
            const float height = kCardPadding * 2.0f + titleHeight +
                                 (card.text.empty() ? 0.0f : kCardGap + heightOf(layout.text));

            // On the right of the ring, or on its left where there is no room.
            const bool fits = ring.x + kCardDistance + width < painter.GetCanvas().Width() - kSideMargin;
            const float left = fits ? ring.x + kCardDistance : ring.x - kCardDistance - width;
            layout.area = Rect::FromSize(left, ring.y - height * 0.4f, width, height);
            layout.captionAt = {left + kCardPadding, layout.area.top + kCardPadding};
            layout.textAt = {left + kCardPadding, layout.captionAt.y + titleHeight + kCardGap};
            return layout;
        }

        void DrawCard(Painter& painter, Vec2 ring, const Card& card)
        {
            const CardLayout layout = LayOutCard(painter, ring, card);
            painter.FillRect(layout.area, kDark.WithAlpha(222));
            painter.DrawString(layout.captionAt, layout.caption, layout.title);
            painter.DrawString(layout.textAt, card.text, layout.text);

            painter.DrawOutlinedString({ring.x, ring.y + kDistanceTop}, card.distance,
                                       {fonts::HeadingBold(), kDistanceSize, kWhite, 0.02f}, kOutline, TextAlign::Center);
        }

        // A mouse pointer: an arrow with its tip at the top left, white in a dark outline.
        void DrawArrow(Painter& painter, Vec2 tip)
        {
            constexpr std::array<Vec2, 4> kOutside{{{-3.0f, -5.0f}, {-3.0f, 30.0f}, {8.0f, 23.0f}, {23.5f, 21.0f}}};
            constexpr std::array<Vec2, 4> kInside{{{0.0f, 0.0f}, {0.0f, 24.0f}, {7.0f, 19.4f}, {17.0f, 18.0f}}};
            for (const auto& [corners, color] : {std::pair(kOutside, kDark), std::pair(kInside, kWhite)})
            {
                std::array<Vec2, 4> placed = corners;
                for (Vec2& corner : placed)
                {
                    corner = {tip.x + corner.x, tip.y + corner.y};
                }
                painter.FillPolygon(placed, color);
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
            FillPin(painter, center, kPinRadius + 2.0f, kPinHeight + 3.4f, kDark);
            FillPin(painter, center, kPinRadius, kPinHeight, kWaypoint);
            FillDisk(painter, center, 5.4f, kDark);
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

    Vec2 WaypointCenter(Vec2 waypoint)
    {
        return {waypoint.x, waypoint.y - kPinHeight * 0.7f};
    }

    bool IsOnPlayer(Vec2 cursor, Vec2 player)
    {
        return std::hypot(cursor.x - player.x, cursor.y - player.y) <= kPlayerRadius;
    }

    void AddFrameAreas(const Painter& painter, const View& view, std::vector<Rect>& areas)
    {
        const render::Canvas& canvas = painter.GetCanvas();
        const float width = canvas.Width();
        const float height = canvas.Height();
        const float prompts = static_cast<float>(view.prompts.size()) * kPromptPitch;
        areas.push_back({0.0f, 0.0f, width, kBarHeight});
        areas.push_back({width - kPromptRight - 190.0f, kBarHeight, width, kMoneyTop + kMoneySize});
        areas.push_back({width - kPromptRight - 300.0f, height - kPromptBottom - prompts, width, height});
        areas.push_back({0.0f, height - kPlaceBottom - kPlaceHeight, kSideMargin + 260.0f, height});
        if (view.player)
        {
            const Vec2 player = view.player->position;
            areas.push_back({player.x - kPlayerRadius, player.y - kPlayerRadius, player.x + kPlayerRadius,
                             player.y + kPlayerRadius});
        }
        if (view.waypoint)
        {
            areas.push_back({view.waypoint->x - kPinRadius, view.waypoint->y - kPinHeight - kPinRadius,
                             view.waypoint->x + kPinRadius, view.waypoint->y});
        }
        if (view.card)
        {
            areas.push_back(LayOutCard(painter, view.cursor, *view.card).area);
            // A name right beside the distance would read as one text with it.
            constexpr float kHalfWidth = 64.0f;
            areas.push_back({view.cursor.x - kHalfWidth, view.cursor.y, view.cursor.x + kHalfWidth,
                             view.cursor.y + kDistanceTop + kDistanceSize});
        }
    }

    void DrawPlaces(Painter& painter, const View& view)
    {
        if (view.player)
        {
            DrawPlayer(painter, *view.player);
        }
        if (view.waypoint)
        {
            DrawWaypoint(painter, *view.waypoint);
        }
        if (view.waypointRing)
        {
            DrawRing(painter, *view.waypointRing, kWaypointRingRadius, kWaypoint);
        }
    }

    void DrawFrame(Painter& painter, const View& view)
    {
        DrawBar(painter, view);
        DrawPlace(painter, view);
        DrawPromptColumn(painter, view.prompts);
    }

    void DrawPointer(Painter& painter, const View& view)
    {
        if (view.card)
        {
            DrawCard(painter, view.cursor, *view.card);
        }
        DrawRing(painter, view.cursor, kRingRadius, kWhite);
        if (view.pointer)
        {
            DrawArrow(painter, *view.pointer);
        }
    }
}
