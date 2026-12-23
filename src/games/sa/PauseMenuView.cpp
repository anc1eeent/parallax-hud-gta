#include "games/sa/PauseMenuView.h"

#include <cstddef>
#include <cstdint>
#include <format>
#include <string>

#include "core/Version.h"
#include "core/render/Color.h"
#include "games/sa/Fonts.h"
#include "games/sa/PauseBackdrop.h"

namespace parallax::sa::pause_menu
{
    namespace
    {
        using localization::Tr;
        using render::Color;
        using render::Painter;
        using render::Rect;
        using render::TextAlign;

        constexpr Color kWhite = render::colors::kWhite;
        constexpr Color kInk = Color::FromHex(0x16201A); // text on the white bar

        // The panel: the settings screen's gradient, darker so white text stays readable, and slightly
        // transparent towards the right so the game shows through.
        constexpr Color kPanelTopLeft = Color::FromHex(0x4F6C49);
        constexpr Color kPanelTopRight = Color::FromHex(0x5E7E57).WithAlpha(236);
        constexpr Color kPanelBottomRight = Color::FromHex(0x33502F).WithAlpha(236);
        constexpr Color kPanelBottomLeft = Color::FromHex(0x263D26);

        // Layout in virtual units (1920x1080 reference), after GTA 6's proportions.
        constexpr float kPanelWidth = 544.0f;
        constexpr float kPanelMargin = 32.0f;
        constexpr float kRowLeft = kPanelMargin;
        constexpr float kRowRight = kPanelWidth - kPanelMargin;
        constexpr float kFirstRowTop = 216.0f;
        constexpr float kRowHeight = 64.0f;
        constexpr float kMainRowPitch = 72.0f;
        constexpr float kPageRowPitch = 66.0f;

        constexpr float kLogoTop = 48.0f;
        constexpr float kLogoHeight = 92.0f;
        constexpr float kHeadingTop = 46.0f;
        constexpr float kHeadingSize = 56.0f;

        constexpr float kIconSize = 32.0f;
        constexpr float kIconCenter = 32.0f; // from the row's left edge
        constexpr float kLabelAfterIcon = 62.0f;
        constexpr float kLabelAlone = 20.0f;
        constexpr float kLabelSize = 29.0f;

        constexpr float kFooterLine = 88.0f; // from the bottom of the screen
        constexpr float kFooterTextSize = 24.0f;
        constexpr float kPromptMargin = 56.0f;

        // While the menu opens, the panel slides in from this far to the left.
        constexpr float kSlideDistance = 48.0f;

        // Fast at first, then slowing down, so the menu feels immediate.
        float EaseOut(float t)
        {
            const float left = 1.0f - t;
            return 1.0f - left * left * left;
        }

        // The white bar behind the selected item: solid under the label, fading towards the right.
        void DrawHighlight(Painter& painter, const Rect& row, float opacity)
        {
            const Color solid = kWhite.Faded(opacity);
            const Color half = kWhite.WithAlpha(118).Faded(opacity);
            const Color faint = kWhite.WithAlpha(72).Faded(opacity);
            const float solidRight = row.left + row.Width() * 0.45f;
            const float halfRight = row.left + row.Width() * 0.74f;
            painter.FillRect({row.left, row.top, solidRight, row.bottom}, solid);
            painter.FillHorizontalGradient({solidRight, row.top, halfRight, row.bottom}, solid, half);
            painter.FillHorizontalGradient({halfRight, row.top, row.right, row.bottom}, half, faint);
            painter.StrokeRect(row, 1.5f, kWhite.WithAlpha(90).Faded(opacity));
        }

        // A thin line that fades out to the right.
        void DrawLine(Painter& painter, float left, float right, float y, float opacity)
        {
            const Color color = kWhite.WithAlpha(80).Faded(opacity);
            painter.FillHorizontalGradient({left, y - 0.75f, right, y + 0.75f}, color, color.WithAlpha(0));
        }
    }

    Rect RowArea(bool hasHeading, float row)
    {
        const float top = kFirstRowTop + row * (hasHeading ? kPageRowPitch : kMainRowPitch);
        return {kRowLeft, top, kRowRight, top + kRowHeight};
    }

    void Draw(Painter& painter, const View& view)
    {
        const float open = EaseOut(view.open);
        pause_backdrop::Draw(painter, open);

        const float bottom = painter.GetCanvas().Height();
        const float x = -kSlideDistance * (1.0f - open);
        const auto faded = [open](Color color) { return color.Faded(open); };
        painter.FillRect({x, 0.0f, x + kPanelWidth, bottom}, faded(kPanelTopLeft), faded(kPanelTopRight),
                         faded(kPanelBottomRight), faded(kPanelBottomLeft));

        if (view.heading)
        {
            painter.DrawString({x + kPanelMargin, kHeadingTop}, localization::Upper(Tr(*view.heading)),
                               {fonts::Heading(), kHeadingSize, kWhite.Faded(open), 0.02f});
        }
        else
        {
            widgets::DrawLogo(painter, {x + kPanelMargin, kLogoTop}, kLogoHeight, open);
        }

        const bool hasHeading = view.heading.has_value();
        const auto rowArea = [&](float row)
        {
            Rect area = RowArea(hasHeading, row);
            area.left += x;
            area.right += x;
            return area;
        };

        DrawHighlight(painter, rowArea(view.highlight), open);
        for (std::size_t i = 0; i < view.rows.size(); ++i)
        {
            const RowView& row = view.rows[i];
            const Rect area = rowArea(static_cast<float>(i));
            const bool selected = static_cast<int>(i) == view.selected;
            const Color ink = (selected ? kInk : kWhite).Faded(open);
            const float centerY = (area.top + area.bottom) * 0.5f;

            float labelLeft = area.left + kLabelAlone;
            if (row.icon)
            {
                const float iconLeft = area.left + kIconCenter - kIconSize * 0.5f;
                icons::Draw(painter, Rect::FromSize(iconLeft, centerY - kIconSize * 0.5f, kIconSize, kIconSize),
                            *row.icon, selected, ink);
                labelLeft = area.left + kLabelAfterIcon;
            }
            painter.DrawStringInRect({labelLeft, area.top, area.right, area.bottom}, Tr(row.label),
                                     {fonts::Text(), kLabelSize, ink, 0.0f}, TextAlign::Left);
            if (hasHeading && !selected)
            {
                DrawLine(painter, area.left, area.right, area.bottom + (kPageRowPitch - kRowHeight) * 0.5f, open);
            }
        }

        // The mod's version, where GTA 6 shows its build number: worth having on screenshots of problems.
        if (hasHeading)
        {
            const float lineY = bottom - kFooterLine;
            DrawLine(painter, x + kRowLeft, x + kRowRight, lineY, open);
            painter.DrawString({x + kRowLeft, lineY + 24.0f}, std::format("ParallaxHUD {}", kVersion),
                               {fonts::Text(), kFooterTextSize, kWhite.WithAlpha(210).Faded(open), 0.0f});
        }

        widgets::DrawPrompts(painter, view.prompts, open, kPromptMargin);
    }
}
