#include "games/sa/Widgets.h"

#include <algorithm>
#include <array>
#include <format>
#include <string>
#include <utility>

#include "core/render/Color.h"
#include "games/sa/ButtonPicture.h"
#include "games/sa/Fonts.h"
#include "games/sa/MenuKeys.h"
#include "games/sa/Multiplayer.h"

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
        constexpr float kButtonGap = 8.0f; // between two buttons of one prompt

        TextStyle KeyLabelStyle(float opacity)
        {
            return {fonts::HeadingBold(), 26.0f, kKeyLabel.Faded(opacity), 0.02f};
        }

        TextStyle PromptStyle(float opacity)
        {
            return {fonts::Heading(), 30.0f, kWhite.Faded(opacity), 0.04f};
        }

        bool ShowsButton(const Prompt& prompt)
        {
            return prompt.button != gamepad::Button::None && menu_keys::ByGamepad();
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

    float PromptKeyWidth(const Painter& painter, const Prompt& prompt)
    {
        if (!ShowsButton(prompt))
        {
            return prompt.key ? KeyWidth(painter, prompt.key) : 0.0f;
        }
        const menu_keys::Style style = menu_keys::ButtonStyle();
        float width = button_picture::Width(painter, prompt.button, style, kKeyHeight);
        if (prompt.secondButton != gamepad::Button::None)
        {
            width += kButtonGap + button_picture::Width(painter, prompt.secondButton, style, kKeyHeight);
        }
        return width;
    }

    float DrawPromptKey(Painter& painter, float right, float centerY, const Prompt& prompt, float opacity)
    {
        if (!ShowsButton(prompt))
        {
            return prompt.key ? DrawKey(painter, right, centerY, prompt.key, opacity) : 0.0f;
        }
        const menu_keys::Style style = menu_keys::ButtonStyle();
        const float total = PromptKeyWidth(painter, prompt);
        const float top = centerY - kKeyHeight * 0.5f;
        float left = right - total;
        button_picture::Draw(painter, {left, top}, prompt.button, style, kKeyHeight, opacity);
        if (prompt.secondButton != gamepad::Button::None)
        {
            left += button_picture::Width(painter, prompt.button, style, kKeyHeight) + kButtonGap;
            button_picture::Draw(painter, {left, top}, prompt.secondButton, style, kKeyHeight, opacity);
        }
        return total;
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
                right -= DrawPromptKey(painter, right, centerY, *it, opacity) + 12.0f;
            }
            const std::string_view label = localization::Tr(it->label);
            const float width = painter.MeasureString(label, style);
            painter.DrawStringInRect({right - width, centerY - 20.0f, right, centerY + 20.0f}, label, style,
                                     TextAlign::Right);
            right -= width + 44.0f;
        }
    }

    void DrawQuestion(Painter& painter, const localization::Text& title, std::string_view text,
                      std::span<const Prompt> prompts, float opacity)
    {
        constexpr Color kShade = Color::FromHex(0x0A100C);
        constexpr float kSheetHeight = 324.0f;
        constexpr float kTitleTop = 62.0f; // from the top of the sheet
        constexpr float kTitleSize = 56.0f;
        constexpr float kTextWidth = 1010.0f;
        constexpr float kPromptMargin = 64.0f;

        const render::Canvas& canvas = painter.GetCanvas();
        const float top = canvas.Height() - kSheetHeight;
        painter.FillRect({0.0f, 0.0f, canvas.Width(), top}, kShade.WithAlpha(128).Faded(opacity));
        painter.FillRect({0.0f, top, canvas.Width(), canvas.Height()}, kInk.Faded(opacity));
        painter.FillRect({0.0f, top, canvas.Width(), top + 2.0f}, kWhite.WithAlpha(40).Faded(opacity));

        float y = top + kTitleTop;
        painter.DrawString({kMargin, y}, localization::Capitals(localization::Tr(title)),
                           {fonts::HeadingBold(), kTitleSize, kWhite.Faded(opacity), 0.01f});
        y += 58.0f;
        DrawUnderline(painter, kMargin, kMargin + 620.0f, y, opacity);
        const float textWidth = std::min(kTextWidth, canvas.Width() - kMargin * 2.0f);
        DrawParagraph(painter, {kMargin, y + 30.0f}, textWidth, text,
                      {fonts::Text(), 29.0f, kWhite.Faded(opacity), 0.0f}, 42.0f);
        DrawPrompts(painter, prompts, opacity, kPromptMargin);
    }

    std::span<const Prompt> YesOrNo()
    {
        using localization::Text;
        static constexpr Text kYes{"YES", "OUI", "JA", "SÌ", "SÍ", "ТАК", "ДА", "SIM", "EVET"};
        static constexpr Text kNo{"NO", "NON", "NEIN", "NO", "NO", "НІ", "НЕТ", "NÃO", "HAYIR"};
        static constexpr std::array<Prompt, 2> kAnswers{{
            {kYes, "ENTER", gamepad::Button::A},
            {kNo, "BACKSPACE", gamepad::Button::B},
        }};
        return kAnswers;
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

    TextStyle Fitting(const Painter& painter, std::string_view text, TextStyle style, float width)
    {
        constexpr float kStep = 0.88f;
        constexpr int kMostSteps = 5;
        const float needed = painter.MeasureString(text, style);
        float share = 1.0f;
        for (int step = 0; step < kMostSteps && needed * share > width; ++step)
        {
            share *= kStep;
        }
        style.size *= share;
        return style;
    }

    void DrawUnderline(Painter& painter, float left, float right, float y, float opacity)
    {
        painter.FillHorizontalGradient({left, y, right, y + 3.0f}, kGold.Faded(opacity), kGold.WithAlpha(0));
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
        const bool online = multiplayer::IsActive();
        painter.DrawString(topLeft, online ? "SAN ANDREAS" : "GRAND THEFT AUTO",
                           {top, kTopSize * scale, kWhite.Faded(opacity), 0.12f});
        painter.DrawString({topLeft.x, topLeft.y + kBottomOffset * scale}, online ? "MULTIPLAYER" : "SAN ANDREAS",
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

    namespace
    {
        constexpr localization::Text kSaved{"Game saved", "Partie sauvegardée", "Spiel gespeichert", "Partita salvata",
                              "Partida guardada", "Гру збережено", "Игра сохранена", "Jogo salvo", "Oyun kaydedildi"};
        constexpr float kSavedDisc = 40.0f;
        constexpr float kSavedGap = 18.0f;

        TextStyle SavedStyle(float opacity)
        {
            return {fonts::TextMedium(), 29.0f, kWhite.Faded(opacity), 0.0f};
        }
    }

    float SavedWidth(const Painter& painter)
    {
        return kSavedDisc + kSavedGap + painter.MeasureString(localization::Tr(kSaved), SavedStyle(1.0f));
    }

    void DrawSaved(Painter& painter, render::Vec2 topLeft, float opacity, bool overWorld)
    {
        const Rect disc = Rect::FromSize(topLeft.x, topLeft.y, kSavedDisc, kSavedDisc);
        painter.FillRoundedRect(disc, kSavedDisc * 0.5f, Color::FromHex(0xA6DB72).Faded(opacity));
        const auto line = [&](render::Vec2 a, render::Vec2 b, render::Vec2 c, render::Vec2 d)
        {
            const std::array<render::Vec2, 4> corners{{{disc.left + a.x, disc.top + a.y},
                                                       {disc.left + b.x, disc.top + b.y},
                                                       {disc.left + c.x, disc.top + c.y},
                                                       {disc.left + d.x, disc.top + d.y}}};
            painter.FillPolygon(corners, kInk.Faded(opacity));
        };
        line({9.6f, 21.4f}, {12.4f, 18.6f}, {18.4f, 24.6f}, {17.0f, 28.8f});
        line({15.6f, 27.4f}, {27.6f, 13.2f}, {30.6f, 15.8f}, {17.0f, 28.8f + 2.0f});
        const TextStyle style = SavedStyle(opacity);
        const std::string_view text = localization::Tr(kSaved);
        const float left = disc.right + kSavedGap;
        if (overWorld && style.font)
        {
            const float top = (disc.top + disc.bottom - style.font->CapHeight(style.size)) * 0.5f;
            painter.DrawOutlinedString({left, top}, text, style,
                                       {render::colors::kBlack.WithAlpha(120).Faded(opacity), 1.5f});
            return;
        }
        painter.DrawStringInRect({left, disc.top, left + SavedWidth(painter), disc.bottom}, text, style,
                                 TextAlign::Left);
    }

    std::vector<std::string> BreakLines(const Painter& painter, float width, std::string_view text, const TextStyle& style)
    {
        std::vector<std::string> lines;
        std::string line;
        std::size_t start = 0;
        while (start < text.size())
        {
            const std::size_t end = std::min(text.find(' ', start), text.size());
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
                lines.push_back(std::move(line));
                candidate = std::string(word);
            }
            line = std::move(candidate);
        }
        if (!line.empty())
        {
            lines.push_back(std::move(line));
        }
        return lines;
    }

    float DrawParagraph(Painter& painter, render::Vec2 topLeft, float width, std::string_view text,
                        const TextStyle& style, float lineHeight)
    {
        float y = topLeft.y;
        for (const std::string& line : BreakLines(painter, width, text, style))
        {
            painter.DrawString({topLeft.x, y}, line, style);
            y += lineHeight;
        }
        return y;
    }
}
