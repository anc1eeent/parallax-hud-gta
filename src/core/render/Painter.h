// Draws flat 2D shapes on the virtual canvas: rectangles, gradients, rounded rectangles, outlines.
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

#include "core/render/Canvas.h"
#include "core/render/Color.h"
#include "core/render/Geometry.h"

namespace parallax::render
{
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

        // An outline drawn inside the rectangle's edges, at least one pixel thick.
        void StrokeRect(const Rect& rect, float thickness, Color color);

    private:
        // The render states a Painter changes, in the same order as the list in Painter.cpp.
        static constexpr int kSavedStateCount = 11;

        void FillScreenRect(const Rect& pixels, Color topLeft, Color topRight, Color bottomRight, Color bottomLeft);

        const Canvas& canvas_;
        std::array<void*, kSavedStateCount> savedStates_{};
        float screenZ_ = 0.0f;
        float recipCameraZ_ = 1.0f;
    };
}
