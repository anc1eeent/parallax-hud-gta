// Draws on the virtual canvas: rectangles, gradients, rounded rectangles, polygons, arcs, pictures and text.
//
// Built on RenderWare's immediate-mode 2D API (Im2D), which San Andreas, Vice City and III all share,
// so the same code serves every game. All coordinates and sizes are in virtual canvas units.
//
// Like QPainter, a Painter draws only while it exists. The constructor saves the game's render states
// and sets the ones 2D shapes need; the destructor puts the game's states back, so the game's own
// drawing is never affected. Create one where a block of drawing starts, inside the game's 2D pass:
//
//     const render::Canvas canvas(SCREEN_WIDTH, SCREEN_HEIGHT);
//     render::Painter painter(canvas);
//     painter.FillRoundedRect(canvas.Place(render::Anchor::Center, {}, {600, 300}), 12, panelColor);

#pragma once

#include <array>
#include <span>
#include <string_view>

#include "core/render/Canvas.h"
#include "core/render/Color.h"
#include "core/render/Font.h"
#include "core/render/Geometry.h"
#include "core/render/Image.h"

namespace parallax::render
{
    // A part of a picture and where it goes.
    struct ImagePiece
    {
        Rect target;
        Rect part; // in pixels of the picture
        Color tint = colors::kWhite;
    };

    // A line around letters, so that they can be read on any background.
    struct TextOutline
    {
        Color color = colors::kBlack;
        float reach = 2.0f; // how far it goes beyond the letters
    };

    class Painter
    {
    public:
        explicit Painter(const Canvas& canvas);
        ~Painter();

        // A Painter owns the saved render states, so it can't be copied.
        Painter(const Painter&) = delete;
        Painter& operator=(const Painter&) = delete;

        const Canvas& GetCanvas() const
        {
            return canvas_;
        }

        void FillRect(const Rect& rect, Color color);

        // A rectangle with a color per corner, blended smoothly across it.
        void FillRect(const Rect& rect, Color topLeft, Color topRight, Color bottomRight, Color bottomLeft);

        void FillVerticalGradient(const Rect& rect, Color top, Color bottom);
        void FillHorizontalGradient(const Rect& rect, Color left, Color right);

        // A rectangle with rounded corners and smooth (anti-aliased) curved edges. The radius is clamped
        // to half of the shorter side, so a large radius gives a pill shape.
        void FillRoundedRect(const Rect& rect, float radius, Color color);

        // The outline of a rounded rectangle, drawn inside its edges, with smooth curves.
        void StrokeRoundedRect(const Rect& rect, float radius, float thickness, Color color);

        // An outline drawn inside the rectangle's edges, at least one pixel thick.
        void StrokeRect(const Rect& rect, float thickness, Color color);

        // A four-sided shape from its corners in order around it, for slanted shapes such as tabs.
        // The edges are hard (not anti-aliased), which is fine for straight, slightly slanted lines.
        void FillQuad(Vec2 a, Vec2 b, Vec2 c, Vec2 d, Color color);

        // Any shape whose corners can all be seen from the average of them, such as a triangle or an arrow head,
        // with smooth edges. The corners go around it in order, in either direction.
        void FillPolygon(std::span<const Vec2> corners, Color color);

        // A part of a ring, with smooth edges. Angles are in radians, clockwise from the right. `radius` is the
        // distance from the center to the middle of the line.
        void StrokeArc(Vec2 center, float radius, float thickness, float fromAngle, float toAngle, Color color);

        // Makes everything already drawn inside `rect` darker or brighter: multiplies its colors by
        // `factor`, from 0 (black) to 2 (twice as bright). Black stays black.
        void ScaleColors(const Rect& rect, float factor);

        // A picture stretched over `rect`. The tint multiplies the picture's colors; its alpha fades
        // the whole picture, so colors::kWhite.Faded(0.5f) draws it half transparent.
        void DrawImage(const Rect& rect, const Image& image, Color tint = colors::kWhite);

        // The same for a picture of the game or of another mod.
        void DrawRaster(const Rect& rect, RwRaster* raster, Color tint = colors::kWhite);

        // Many parts of one picture, in one draw call: later ones lie on top of earlier ones. They may lie between
        // two pixels of the screen, so what moves does it smoothly.
        void DrawImagePieces(const Image& image, std::span<const ImagePiece> pieces);

        // One line of text. `position.y` is the top of the capital letters, which is how text is
        // usually lined up with other elements; `position.x` is the left edge, the center or the right
        // edge, depending on `align`. Draws nothing if the style has no font.
        // (Not called DrawText: <windows.h> defines DrawText as a macro, which would rename it.)
        void DrawString(Vec2 position, std::string_view text, const TextStyle& style, TextAlign align = TextAlign::Left);

        // The same with a line around the letters, still in one draw call.
        void DrawOutlinedString(Vec2 position, std::string_view text, const TextStyle& style, const TextOutline& outline,
                                TextAlign align = TextAlign::Left);

        // One line of text with its capital letters centered vertically in `rect`, aligned to the
        // rectangle's left edge, center or right edge. For buttons, tabs and key caps.
        void DrawStringInRect(const Rect& rect, std::string_view text, const TextStyle& style,
                              TextAlign align = TextAlign::Center);

        // Width of a line of text in virtual units; 0 if the style has no font.
        float MeasureString(std::string_view text, const TextStyle& style) const;

    private:
        // The render states a Painter changes, in the same order as the list in Painter.cpp.
        static constexpr int kSavedStateCount = 13;

        // A picture stretched over `rect`; `uv` is the part of it that is used.
        void DrawTexture(const Rect& rect, RwRaster* texture, const Rect& uv, Color tint);

        void FillScreenRect(const Rect& pixels, Color topLeft, Color topRight, Color bottomRight, Color bottomLeft);

        // Draws a filled shape from the shared vertex storage: its center, `points` corners just inside the edge,
        // and the same corners just outside it.
        void DrawFan(int points);

        // Draws lines of vertices that run side by side as bands: `lines` lines of `points` vertices each, line by
        // line in the shared vertex storage. A closed band ends where it began.
        void DrawBands(int lines, int points, bool closed);

        // Lays out a line of text into the shared letter storage. Returns the atlas with its letters, or nullptr if
        // there is nothing to draw.
        RwRaster* LayOutString(Vec2 position, std::string_view text, const TextStyle& style, TextAlign align);

        // Textured rectangles gather in the shared vertex storage until DrawQuads() draws them all at once.
        // Everything here is in screen pixels.
        void AddQuad(const Rect& pixels, const Rect& uv, Color color);
        void AddLetters(Vec2 offset, Color color);
        void DrawQuads(RwRaster* texture);

        const Canvas& canvas_;
        std::array<void*, kSavedStateCount> savedStates_{};
        float screenZ_ = 0.0f;
        float recipCameraZ_ = 1.0f;
    };
}
