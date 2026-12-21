#include "games/sa/RenderTest.h"

#include <plugin.h>
#include <extensions/Screen.h>

#include <array>
#include <cstdint>
#include <format>
#include <string>

#include "core/Log.h"
#include "core/render/Canvas.h"
#include "core/render/Color.h"
#include "core/render/Font.h"
#include "core/render/Painter.h"
#include "games/sa/Fonts.h"

namespace parallax::sa::render_test
{
    namespace
    {
        using render::Anchor;
        using render::Canvas;
        using render::Color;
        using render::Painter;
        using render::Rect;
        using render::TextAlign;
        using render::TextStyle;

        constexpr Color kPanel = Color::FromHex(0x0F1115).WithAlpha(210);
        constexpr Color kReference = Color::FromHex(0xFFC83D);
        constexpr Color kMarker = Color::FromHex(0x4FC3F7);
        constexpr Color kAccent = Color::FromHex(0xE0457B);
        constexpr Color kWhite = render::colors::kWhite;

        bool gVisible = false;

        // A square at every anchor, pushed inwards so it stays fully on screen.
        void DrawAnchorMarkers(Painter& painter)
        {
            constexpr std::array kAnchors{
                Anchor::TopLeft,    Anchor::Top,    Anchor::TopRight,
                Anchor::Left,       Anchor::Center, Anchor::Right,
                Anchor::BottomLeft, Anchor::Bottom, Anchor::BottomRight,
            };
            constexpr float kSize = 48.0f;
            constexpr float kInset = 24.0f;

            const Canvas& canvas = painter.GetCanvas();
            for (Anchor anchor : kAnchors)
            {
                // Left anchors move right, right anchors move left, centered ones stay put.
                const render::Vec2 point = canvas.AnchorPoint(anchor);
                const float dx = point.x == 0.0f ? kInset : (point.x == canvas.Width() ? -kInset : 0.0f);
                const float dy = point.y == 0.0f ? kInset : (point.y == canvas.Height() ? -kInset : 0.0f);
                painter.FillRect(canvas.Place(anchor, {dx, dy}, {kSize, kSize}), kMarker);
            }
        }

        // Every shape the Painter draws. Returns the bottom of the section.
        float DrawShapes(Painter& painter, float left, float top)
        {
            // Gradients.
            painter.FillHorizontalGradient(Rect::FromSize(left, top, 440.0f, 40.0f), kAccent, kAccent.WithAlpha(0));
            painter.FillVerticalGradient(Rect::FromSize(left + 480.0f, top, 440.0f, 40.0f), kWhite, kMarker);
            top += 72.0f;
            painter.FillRect(Rect::FromSize(left, top, 120.0f, 120.0f), kAccent, kMarker, kReference, kWhite);

            // Transparency steps over the world behind the panel.
            for (int i = 0; i < 6; ++i)
            {
                const auto alpha = static_cast<std::uint8_t>(255 - i * 45);
                painter.FillRect(Rect::FromSize(left + 160.0f + i * 50.0f, top, 40.0f, 120.0f), kWhite.WithAlpha(alpha));
            }

            // Outlines: 1, 2 and 4 units thick.
            float x = left + 500.0f;
            for (float thickness : {1.0f, 2.0f, 4.0f})
            {
                painter.StrokeRect(Rect::FromSize(x, top, 120.0f, 120.0f), thickness, kWhite);
                x += 140.0f;
            }
            top += 160.0f;

            // Rounded corners from small to a pill, then a key-cap-sized box.
            x = left;
            for (float radius : {4.0f, 12.0f, 24.0f, 60.0f})
            {
                painter.FillRoundedRect(Rect::FromSize(x, top, 160.0f, 120.0f), radius, kWhite.WithAlpha(230));
                x += 190.0f;
            }
            painter.FillRoundedRect(Rect::FromSize(x, top + 40.0f, 90.0f, 40.0f), 7.0f, kWhite.WithAlpha(230));
            return top + 120.0f;
        }

        // Both fonts at several sizes, with tracking.
        void DrawTextSamples(Painter& painter, float left, float top)
        {
            painter.DrawString({left, top}, "HORIZONTAL AIM SENSITIVITY", {fonts::Heading(), 44.0f, kWhite, 0.02f});
            top += 72.0f;

            for (float size : {18.0f, 24.0f, 32.0f, 48.0f})
            {
                const std::string line = std::format("{:.0f} \xE2\x80\x94 Sphinx of black quartz, judge my vow", size);
                painter.DrawString({left, top}, line, {fonts::Text(), size, kWhite, 0.0f});
                top += size * 1.5f;
            }
        }

        // Left, centered and right-aligned text against one guide line, and cap-height guides on a
        // large sample: the lines must touch the tops of the capitals and the baseline.
        void DrawAlignment(Painter& painter, float guideX, float top)
        {
            painter.FillRect({guideX - 1.0f, top - 10.0f, guideX + 1.0f, top + 140.0f}, kAccent);
            const TextStyle style{fonts::TextMedium(), 28.0f, kWhite, 0.0f};
            painter.DrawString({guideX, top}, "Left", style, TextAlign::Left);
            painter.DrawString({guideX, top + 48.0f}, "Center", style, TextAlign::Center);
            painter.DrawString({guideX, top + 96.0f}, "Right", style, TextAlign::Right);

            const TextStyle big{fonts::TextBold(), 72.0f, kWhite, 0.0f};
            const float sampleTop = top + 190.0f;
            const float capHeight = big.font ? big.font->CapHeight(big.size) : 0.0f;
            const float width = painter.MeasureString("Hxg", big);
            const float sampleLeft = guideX - width * 0.5f;
            painter.FillRect({sampleLeft - 20.0f, sampleTop - 1.0f, sampleLeft + width + 20.0f, sampleTop + 1.0f}, kReference);
            painter.FillRect({sampleLeft - 20.0f, sampleTop + capHeight - 1.0f, sampleLeft + width + 20.0f,
                              sampleTop + capHeight + 1.0f},
                             kReference);
            painter.DrawString({sampleLeft, sampleTop}, "Hxg", big);
        }

        // One line at the bottom of the screen: real resolution, canvas size and scale.
        void DrawInfo(Painter& painter)
        {
            const Canvas& canvas = painter.GetCanvas();
            const std::string info =
                std::format("Render test (F9)   screen {:.0f}x{:.0f}   canvas {:.0f}x{:.0f}   scale {:.3f}",
                            canvas.ToScreen(canvas.Width()), canvas.ToScreen(canvas.Height()), canvas.Width(),
                            canvas.Height(), canvas.Scale());
            painter.DrawString(canvas.Place(Anchor::Bottom, {0.0f, -110.0f}), info,
                               {fonts::TextMedium(), 24.0f, kWhite, 0.0f}, TextAlign::Center);
        }

        void Draw()
        {
            if (!gVisible)
            {
                return;
            }

            const Canvas canvas(SCREEN_WIDTH, SCREEN_HEIGHT);
            Painter painter(canvas);

            // The 1920x1080 reference area. On a 16:9 screen it traces the screen edges; on other
            // shapes it shows where the extra room goes.
            painter.StrokeRect(canvas.Place(Anchor::Center, {}, {Canvas::kReferenceWidth, Canvas::kReferenceHeight}),
                               3.0f, kReference);
            DrawAnchorMarkers(painter);

            const Rect panel = canvas.Place(Anchor::Center, {}, {1240.0f, 740.0f});
            painter.FillRoundedRect(panel, 16.0f, kPanel);
            const float left = panel.left + 40.0f;
            const float shapesBottom = DrawShapes(painter, left, panel.top + 40.0f);
            DrawTextSamples(painter, left, shapesBottom + 36.0f);
            DrawAlignment(painter, panel.right - 170.0f, shapesBottom + 36.0f);
            DrawInfo(painter);
        }

        void HandleInput()
        {
            static bool wasDown = false;
            const bool isDown = (GetAsyncKeyState(VK_F9) & 0x8000) != 0;
            if (isDown && !wasDown)
            {
                gVisible = !gVisible;
                log::Info("Render test {}", gVisible ? "shown" : "hidden");
            }
            wasDown = isDown;
        }
    }

    void Install()
    {
        plugin::Events::drawingEvent += [] { Draw(); };
        plugin::Events::gameProcessEvent += [] { HandleInput(); };
    }
}
