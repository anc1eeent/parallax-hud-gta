#include "games/sa/Tabs.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>

#include "core/Gamepad.h"
#include "core/render/Canvas.h"
#include "core/render/Color.h"
#include "core/render/Font.h"
#include "games/sa/Fonts.h"
#include "games/sa/Multiplayer.h"
#include "games/sa/ScreenBackground.h"
#include "games/sa/Widgets.h"

namespace parallax::sa::tabs
{
    namespace
    {
        using Clock = std::chrono::steady_clock;
        using localization::Text;
        using localization::Tr;
        using render::Color;
        using render::Painter;
        using render::Rect;
        using render::TextAlign;
        using render::TextStyle;
        using render::Vec2;
        using widgets::kGold;
        using widgets::kInk;
        using widgets::kMargin;

        constexpr Color kWhite = render::colors::kWhite;
        constexpr Color kMoney = Color::FromHex(0xC6F29A);

        // Layout in virtual units (1920x1080 reference), after GTA 6's proportions.
        constexpr float kTitleSize = 42.0f;
        constexpr float kTitleGap = 46.0f;
        constexpr float kUnderlineTop = 77.0f;
        constexpr float kTimeSize = 28.0f;
        constexpr float kMoneySize = 38.0f;

        constexpr float kListTop = 190.0f;
        constexpr float kListWidth = 500.0f;
        constexpr float kRowPitch = 66.0f;
        constexpr float kRowPadding = 24.0f;

        constexpr float kPageWidth = 1000.0f;
        constexpr float kPageRight = 100.0f; // from the right edge of the screen
        constexpr float kPageGap = 64.0f;    // between the list and the page, at least
        constexpr float kPageBottom = 176.0f; // from the bottom of the screen

        // A line fades out over this distance at the ends of the page.
        constexpr float kFadeDistance = 36.0f;
        constexpr float kNotch = 96.0f;

        constexpr std::array<Text, kTabCount> kTitles{{
            localization::Same("CJ", "СІДЖЕЙ", "СИ-ДЖЕЙ"),
            {"MAP", "CARTE", "KARTE", "MAPPA", "MAPA", "КАРТА", "КАРТА", "MAPA", "HARİTA"},
            {"BRIEF", "BRIEFING", "BRIEFING", "BRIEFING", "INFORME", "БРИФІНГ", "БРИФИНГ", "RESUMO", "ÖZET"},
            {"STATS", "STATS", "STATISTIK", "STATISTICHE", "ESTADÍSTICAS", "СТАТИСТИКА", "СТАТИСТИКА", "ESTATÍSTICAS",
             "İSTATİSTİKLER"},
        }};

        constexpr widgets::Prompt kPrevious{{}, "Q", gamepad::Button::LB};
        constexpr widgets::Prompt kNext{{}, "E", gamepad::Button::RB};

        // Where things were drawn last, for the mouse.
        struct Drawn
        {
            std::array<Rect, kTabCount> titles{};
            Rect previous{};
            Rect next{};
            Tab open = Tab::Map;
        };
        constinit Drawn gDrawn;

        // The line under the title of the open tab, on its way there from the last one.
        struct Underline
        {
            float left = 0.0f;
            float right = 0.0f;
            Clock::time_point drawnAt;
        };
        constinit Underline gUnderline;

        bool Contains(const Rect& rect, Vec2 point)
        {
            return point.x >= rect.left && point.x < rect.right && point.y >= rect.top && point.y < rect.bottom;
        }

        TextStyle TitleStyle(Color color)
        {
            return {fonts::HeadingBold(), kTitleSize, color, 0.01f};
        }

        void DrawTitle(Painter& painter, const Rect& box, std::string_view title, bool open, float opacity)
        {
            painter.DrawStringInRect({box.left, 22.0f, box.right, 76.0f}, title,
                                     TitleStyle((open ? kGold : kWhite).Faded(opacity)));
        }

        void DrawUnderline(Painter& painter, const Rect& title, float opacity)
        {
            constexpr float kGlideMs = 45.0f;  // most of the way is done in this time
            constexpr float kPauseMs = 250.0f; // after it the bar has just appeared, and nothing moves
            const Clock::time_point now = Clock::now();
            const float passed = std::chrono::duration<float, std::milli>(now - gUnderline.drawnAt).count();
            const float left = passed > kPauseMs ? 0.0f : std::exp(-passed / kGlideMs);
            gUnderline = {std::lerp(title.left, gUnderline.left, left), std::lerp(title.right, gUnderline.right, left), now};
            painter.FillRect({gUnderline.left, kUnderlineTop, gUnderline.right, kUnderlineTop + 4.0f}, kGold.Faded(opacity));
        }

        Rect ListRow(int row)
        {
            return Rect::FromSize(kMargin, kListTop + static_cast<float>(row) * kRowPitch, kListWidth, kRowPitch);
        }
    }

    Tab Neighbor(Tab tab, int direction)
    {
        return static_cast<Tab>((static_cast<int>(tab) + direction + kTabCount) % kTabCount);
    }

    void DrawBar(Painter& painter, Tab open, std::string_view time, std::string_view money, float opacity)
    {
        gDrawn = {};
        gDrawn.open = open;
        if (opacity <= 0.0f)
        {
            return;
        }
        const float width = painter.GetCanvas().Width();
        painter.FillRect({0.0f, 0.0f, width, kBarHeight}, kInk.WithAlpha(237).Faded(opacity));

        const Rect row{kMargin, 22.0f, width - kMargin, 78.0f};
        painter.DrawStringInRect(row, time, {fonts::TextMedium(), kTimeSize, kWhite.Faded(opacity), 0.0f}, TextAlign::Left);
        painter.DrawStringInRect(row, money, {fonts::HeadingBold(), kMoneySize, kMoney.Faded(opacity), 0.01f},
                                 TextAlign::Right);

        std::array<float, kTabCount> widths{};
        for (std::size_t i = 0; i < widths.size(); ++i)
        {
            widths[i] = painter.MeasureString(Tr(kTitles[i]), TitleStyle(kWhite));
        }
        if (multiplayer::IsActive())
        {
            constexpr auto kMap = static_cast<std::size_t>(Tab::Map);
            const float left = (width - widths[kMap]) * 0.5f;
            const Rect title{left, 0.0f, left + widths[kMap], kBarHeight};
            DrawTitle(painter, title, Tr(kTitles[kMap]), true, opacity);
            DrawUnderline(painter, title, opacity);
            return;
        }

        const float previousWidth = widgets::PromptKeyWidth(painter, kPrevious);
        const float nextWidth = widgets::PromptKeyWidth(painter, kNext);
        float total = previousWidth + nextWidth + kTitleGap * static_cast<float>(kTabCount + 1);
        for (const float one : widths)
        {
            total += one;
        }
        constexpr float kCenterY = 50.0f;
        float x = (width - total) * 0.5f;
        widgets::DrawPromptKey(painter, x + previousWidth, kCenterY, kPrevious, opacity);
        gDrawn.previous = {x, 0.0f, x + previousWidth, kBarHeight};
        x += previousWidth + kTitleGap;
        for (std::size_t i = 0; i < widths.size(); ++i)
        {
            gDrawn.titles[i] = {x, 0.0f, x + widths[i], kBarHeight};
            DrawTitle(painter, gDrawn.titles[i], Tr(kTitles[i]), i == static_cast<std::size_t>(open), opacity);
            x += widths[i] + kTitleGap;
        }
        DrawUnderline(painter, gDrawn.titles[static_cast<std::size_t>(open)], opacity);
        widgets::DrawPromptKey(painter, x + nextWidth, kCenterY, kNext, opacity);
        gDrawn.next = {x, 0.0f, x + nextWidth, kBarHeight};
    }

    void DrawBackground(Painter& painter)
    {
        const render::Canvas& canvas = painter.GetCanvas();
        screen_background::Draw(painter, 1.0f, 0.3f);
        painter.FillRect({0.0f, 0.0f, canvas.Width(), canvas.Height()}, kInk.WithAlpha(105));
    }

    std::optional<Tab> At(Vec2 point)
    {
        for (std::size_t i = 0; i < gDrawn.titles.size(); ++i)
        {
            // Half of the gap to the next title belongs to each of them.
            const Rect& title = gDrawn.titles[i];
            if (Contains({title.left - kTitleGap * 0.5f, title.top, title.right + kTitleGap * 0.5f, title.bottom}, point) &&
                title.right > title.left)
            {
                return static_cast<Tab>(i);
            }
        }
        if (Contains(gDrawn.previous, point))
        {
            return Neighbor(gDrawn.open, -1);
        }
        if (Contains(gDrawn.next, point))
        {
            return Neighbor(gDrawn.open, 1);
        }
        return std::nullopt;
    }

    void DrawList(Painter& painter, std::span<const Text> items, int selected)
    {
        for (std::size_t i = 0; i < items.size(); ++i)
        {
            const Rect row = ListRow(static_cast<int>(i));
            const bool isSelected = static_cast<int>(i) == selected;
            if (isSelected)
            {
                widgets::DrawHighlight(painter, row, 0.45f, 1.0f);
            }
            else
            {
                widgets::DrawLine(painter, row.left, row.right, row.bottom - 1.0f, 1.0f);
            }
            painter.DrawStringInRect({row.left + kRowPadding, row.top, row.right, row.bottom}, Tr(items[i]),
                                     {fonts::Text(), 29.0f, isSelected ? kInk : kWhite, 0.0f}, TextAlign::Left);
        }
    }

    std::optional<int> ListRowAt(Vec2 point, int count)
    {
        for (int row = 0; row < count; ++row)
        {
            if (Contains(ListRow(row), point))
            {
                return row;
            }
        }
        return std::nullopt;
    }

    Rect PageArea(const render::Canvas& canvas)
    {
        const float right = canvas.Width() - kPageRight;
        const float left = std::max(right - kPageWidth, kMargin + kListWidth + kPageGap);
        return {left, kListTop, right, canvas.Height() - kPageBottom};
    }

    void Scroller::ToTop()
    {
        target_ = 0.0f;
        toEnd_ = false;
        jump_ = true;
    }

    void Scroller::ToEnd()
    {
        toEnd_ = true;
        jump_ = true;
    }

    void Scroller::Scroll(float notches)
    {
        target_ += notches * kNotch;
    }

    void Scroller::Update(float content, float area)
    {
        content_ = content;
        area_ = area;
        const float farthest = std::max(0.0f, content_ - area_);
        target_ = toEnd_ ? farthest : std::clamp(target_, 0.0f, farthest);
        toEnd_ = false;
        // Quick at first, then slowing down. The frame rate changes the speed a little, which nobody sees here.
        constexpr float kCatchUp = 0.35f;
        shown_ = jump_ || std::abs(target_ - shown_) < 0.5f ? target_ : std::lerp(shown_, target_, kCatchUp);
        jump_ = false;
    }

    bool Scroller::IsNeeded() const
    {
        return content_ > area_ + 0.5f;
    }

    float Scroller::Visibility(float top, float bottom) const
    {
        // Only a page that goes on beyond an end fades there.
        const float above = shown_ > 0.5f ? (top + kFadeDistance) / kFadeDistance : 1.0f;
        const float below = shown_ < content_ - area_ - 0.5f ? (area_ + kFadeDistance - bottom) / kFadeDistance : 1.0f;
        return std::clamp(std::min(above, below), 0.0f, 1.0f);
    }

    void Scroller::DrawBar(Painter& painter, const Rect& area) const
    {
        if (!IsNeeded())
        {
            return;
        }
        const float x = area.right + 30.0f;
        const float height = area_ * area_ / content_;
        const float top = area.top + (area_ - height) * (shown_ / (content_ - area_));
        painter.FillRoundedRect({x, area.top, x + 6.0f, area.bottom}, 3.0f, kWhite.WithAlpha(41));
        painter.FillRoundedRect({x, top, x + 6.0f, top + height}, 3.0f, kWhite.WithAlpha(190));
    }
}
