#include "games/sa/RenderTest.h"

#include <plugin.h>
#include <CFont.h>
#include <CRGBA.h>
#include <extensions/Screen.h>

#include <array>
#include <format>
#include <string>

#include "core/Log.h"
#include "core/render/Canvas.h"
#include "core/render/Color.h"
#include "core/render/Painter.h"

namespace parallax::sa::render_test
{
    namespace
    {
        using render::Anchor;
        using render::Canvas;
        using render::Color;
        using render::Painter;
        using render::Rect;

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

        // Every shape the Painter draws, laid out in a panel at the center of the screen.
        void DrawSamples(Painter& painter)
        {
            const Canvas& canvas = painter.GetCanvas();
            const Rect panel = canvas.Place(Anchor::Center, {}, {1000.0f, 560.0f});
            painter.FillRoundedRect(panel, 16.0f, kPanel);

            const float left = panel.left + 40.0f;
            float top = panel.top + 40.0f;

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

            // Rounded corners from small to a pill, then a key-prompt-sized box.
            x = left;
            for (float radius : {4.0f, 12.0f, 24.0f, 60.0f})
            {
                painter.FillRoundedRect(Rect::FromSize(x, top, 160.0f, 120.0f), radius, kWhite.WithAlpha(230));
                x += 190.0f;
            }
            painter.FillRoundedRect(Rect::FromSize(x, top + 43.0f, 90.0f, 34.0f), 6.0f, kWhite.WithAlpha(230));
        }

        // One line of text at the bottom of the screen: real resolution, canvas size and scale.
        void DrawInfo(const Canvas& canvas)
        {
            const std::string info = std::format("Render test (F9)   screen {:.0f}x{:.0f}   canvas {:.0f}x{:.0f}   scale {:.3f}",
                                                 canvas.ToScreen(canvas.Width()), canvas.ToScreen(canvas.Height()),
                                                 canvas.Width(), canvas.Height(), canvas.Scale());

            CFont::SetFontStyle(FONT_SUBTITLES);
            CFont::SetScale(canvas.ToScreen(0.8f), canvas.ToScreen(1.6f));
            CFont::SetColor(CRGBA(255, 255, 255, 255));
            CFont::SetOrientation(ALIGN_CENTER);
            CFont::SetCentreSize(SCREEN_WIDTH);
            CFont::SetProportional(true);
            CFont::SetBackground(false, false);
            CFont::SetDropColor(CRGBA(0, 0, 0, 255));
            CFont::SetDropShadowPosition(1);
            CFont::SetEdge(0);

            const render::Vec2 position = canvas.ToScreen(canvas.Place(Anchor::Bottom, {0.0f, -110.0f}));
            CFont::PrintString(position.x, position.y, info.c_str());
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
            DrawSamples(painter);
            DrawInfo(canvas);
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
