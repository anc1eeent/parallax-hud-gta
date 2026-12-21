// The virtual canvas every UI element is laid out on.
//
// Layout is written in units of a 1920x1080 reference screen, the size the mockups are drawn at.
// The canvas scales those units uniformly to the real resolution, so nothing is ever stretched.
//
// The scale is chosen so the whole 1920x1080 reference area always fits on the screen. When the
// screen's shape differs from 16:9, the canvas grows in one direction instead of cropping:
//
//     1920x1080 (16:9)  ->  canvas 1920 x 1080
//     2560x1080 (21:9)  ->  canvas 2560 x 1080   (wider: room at the sides)
//     1024x768  (4:3)   ->  canvas 1920 x 1440   (taller: room at the top and bottom)
//
// Elements are therefore positioned relative to an anchor (a corner, an edge or the center) rather
// than to fixed coordinates, so they move with the edges of the screen. Unity calls this approach
// "Scale With Screen Size" in "Expand" mode.

#pragma once

#include "core/render/Geometry.h"

namespace parallax::render
{
    // A point of the canvas that elements are positioned from.
    enum class Anchor
    {
        TopLeft,
        Top,
        TopRight,
        Left,
        Center,
        Right,
        BottomLeft,
        Bottom,
        BottomRight,
    };

    class Canvas
    {
    public:
        static constexpr float kReferenceWidth = 1920.0f;
        static constexpr float kReferenceHeight = 1080.0f;

        // A canvas for a screen of the given size in pixels. Cheap: build one per frame from the
        // current resolution, so resolution changes need no extra handling.
        Canvas(float screenWidth, float screenHeight);

        // Size of the canvas in virtual units. At least 1920x1080; one of the two is larger when the
        // screen is not 16:9.
        float Width() const
        {
            return width_;
        }

        float Height() const
        {
            return height_;
        }

        // Screen pixels per virtual unit.
        float Scale() const
        {
            return scale_;
        }

        // The position of an anchor on the canvas, in virtual units.
        Vec2 AnchorPoint(Anchor anchor) const;

        // A point given as an offset from an anchor, in virtual units. Positive offsets go right and down.
        Vec2 Place(Anchor anchor, Vec2 offset) const;

        // A rectangle of the given size whose matching corner or edge sits at `offset` from the anchor.
        // For example, Place(Anchor::BottomRight, {-96, -96}, {400, 50}) puts the rectangle's bottom-right
        // corner 96 units in from the screen's bottom-right corner.
        Rect Place(Anchor anchor, Vec2 offset, Vec2 size) const;

        // Converts virtual units to screen pixels.
        Vec2 ToScreen(Vec2 point) const;

        // Converts a rectangle to screen pixels, with its edges rounded to whole pixels so that flat
        // shapes have crisp edges and neighbouring shapes meet without gaps.
        Rect ToScreen(const Rect& rect) const;

        // Converts a length (a size, a radius, a line thickness) to screen pixels.
        float ToScreen(float length) const
        {
            return length * scale_;
        }

        // Converts a length in screen pixels back to virtual units, e.g. a text width measured by the game.
        float FromScreen(float pixels) const
        {
            return pixels / scale_;
        }

    private:
        float scale_ = 1.0f;
        float width_ = kReferenceWidth;
        float height_ = kReferenceHeight;
    };
}
