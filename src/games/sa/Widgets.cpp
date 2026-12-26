#include "games/sa/Widgets.h"

#include <algorithm>
#include <format>
#include <string>
#include <utility>

#include "core/render/Color.h"
#include "games/sa/Fonts.h"

namespace parallax::sa::widgets
{
    namespace
    {
        using render::Color;
        using render::Painter;
        using render::Rect;
        using render::TextAlign;
        using render::TextStyle;

        constexpr Color kWhite = render::colors::kWhite;
        constexpr Color kKeyFace = kWhite;
        constexpr Color kKeyRingColor = Color::FromHex(0x1C181E).WithAlpha(230);
        constexpr Color kKeyLabel = Color::FromHex(0x18141A);

        constexpr float kKeyRadius = 7.0f;
        constexpr float kKeyRingWidth = 2.0f;
        constexpr float kKeyPadding = 12.0f;

        TextStyle KeyLabelStyle(float opacity)
        {
            return {fonts::HeadingBold(), 26.0f, kKeyLabel.Faded(opacity), 0.02f};
        }

        TextStyle PromptStyle(float opacity)
        {
            return {fonts::Heading(), 30.0f, kWhite.Faded(opacity), 0.04f};
        }
    }

    float KeyWidth(const Painter& painter, const char* key)
    {
        return std::max(kKeyHeight, painter.MeasureString(key, KeyLabelStyle(1.0f)) + kKeyPadding * 2.0f);
    }

    float DrawKey(Painter& painter, float right, float centerY, const char* key, float opacity)
    {
        const float width = KeyWidth(painter, key);
        const Rect box{right - width, centerY - kKeyHeight * 0.5f, right, centerY + kKeyHeight * 0.5f};
        painter.FillRoundedRect(box, kKeyRadius, kKeyRingColor.Faded(opacity));
        painter.FillRoundedRect(box.Inset(kKeyRingWidth), kKeyRadius - kKeyRingWidth, kKeyFace.Faded(opacity));
        painter.DrawStringInRect(box, key, KeyLabelStyle(opacity));
        return width;
    }

    void DrawPrompts(Painter& painter, std::span<const Prompt> prompts, float opacity, float margin)
    {
        const render::Canvas& canvas = painter.GetCanvas();
        const TextStyle style = PromptStyle(opacity);
        const float centerY = canvas.Height() - margin - kKeyHeight * 0.5f;
        float right = canvas.Width() - margin;

        for (auto it = prompts.rbegin(); it != prompts.rend(); ++it)
        {
            if (it->key)
            {
                right -= DrawKey(painter, right, centerY, it->key, opacity) + 12.0f;
            }
            const std::string_view label = localization::Tr(it->label);
            const float width = painter.MeasureString(label, style);
            painter.DrawStringInRect({right - width, centerY - 20.0f, right, centerY + 20.0f}, label, style,
                                     TextAlign::Right);
            right -= width + 44.0f;
        }
    }

    void DrawHighlight(Painter& painter, const Rect& row, float solidPart, float opacity)
    {
        const Color solid = kWhite.Faded(opacity);
        const Color half = kWhite.WithAlpha(118).Faded(opacity);
        const Color faint = kWhite.WithAlpha(72).Faded(opacity);
        const float solidRight = row.left + row.Width() * solidPart;
        const float halfRight = (solidRight + row.right) * 0.5f;
        painter.FillRect({row.left, row.top, solidRight, row.bottom}, solid);
        painter.FillHorizontalGradient({solidRight, row.top, halfRight, row.bottom}, solid, half);
        painter.FillHorizontalGradient({halfRight, row.top, row.right, row.bottom}, half, faint);
        painter.StrokeRect(row, 1.5f, kWhite.WithAlpha(90).Faded(opacity));
    }

    void DrawLine(Painter& painter, float left, float right, float y, float opacity)
    {
        const Color color = kWhite.WithAlpha(80).Faded(opacity);
        painter.FillHorizontalGradient({left, y - 0.75f, right, y + 0.75f}, color, color.WithAlpha(0));
    }

    void DrawLogo(Painter& painter, render::Vec2 topLeft, float height, float opacity)
    {
        const render::Font* top = fonts::Heading();
        const render::Font* bottom = fonts::HeadingBold();
        if (!top || !bottom)
        {
            return;
        }
        // Laid out for a second line of this size, then scaled to the wanted height.
        constexpr float kTopSize = 40.0f;
        constexpr float kBottomSize = 120.0f;
        constexpr float kBottomOffset = 52.0f;
        const float scale = height / (kBottomOffset + bottom->CapHeight(kBottomSize));
        painter.DrawString(topLeft, "GRAND THEFT AUTO", {top, kTopSize * scale, kWhite.Faded(opacity), 0.12f});
        painter.DrawString({topLeft.x, topLeft.y + kBottomOffset * scale}, "SAN ANDREAS",
                           {bottom, kBottomSize * scale, kWhite.Faded(opacity), 0.02f});
    }

    void DrawProgress(Painter& painter, render::Vec2 bottomLeft, float width, const localization::Text& label, float share,
                      float opacity)
    {
        constexpr float kBarHeight = 4.0f;
        constexpr float kLineHeight = 36.0f;
        const TextStyle style{fonts::Text(), 24.0f, kWhite.WithAlpha(230).Faded(opacity), 0.0f};
        const Rect bar{bottomLeft.x, bottomLeft.y - kBarHeight, bottomLeft.x + width, bottomLeft.y};
        const Rect line{bar.left, bar.top - kLineHeight, bar.right, bar.top};
        painter.DrawStringInRect(line, localization::Tr(label), style, TextAlign::Left);
        painter.DrawStringInRect(line, std::format("{}%", static_cast<int>(share * 100.0f)), style, TextAlign::Right);
        painter.FillRect(bar, kWhite.WithAlpha(70).Faded(opacity));
        painter.FillRect({bar.left, bar.top, bar.left + width * share, bar.bottom}, kWhite.Faded(opacity));
    }

    float DrawParagraph(Painter& painter, render::Vec2 topLeft, float width, std::string_view text,
                        const TextStyle& style, float lineHeight)
    {
        float y = topLeft.y;
        std::string line;
        std::size_t start = 0;
        while (start < text.size())
        {
            std::size_t end = text.find(' ', start);
            if (end == std::string_view::npos)
            {
                end = text.size();
            }
            const std::string_view word = text.substr(start, end - start);
            start = end + 1;
            if (word.empty())
            {
                continue;
            }

            std::string candidate = line.empty() ? std::string(word) : line + ' ' + std::string(word);
            // A word that doesn't fit on its own still gets a line of its own.
            if (!line.empty() && painter.MeasureString(candidate, style) > width)
            {
                painter.DrawString({topLeft.x, y}, line, style);
                y += lineHeight;
                candidate = std::string(word);
            }
            line = std::move(candidate);
        }
        if (!line.empty())
        {
            painter.DrawString({topLeft.x, y}, line, style);
            y += lineHeight;
        }
        return y;
    }
}
