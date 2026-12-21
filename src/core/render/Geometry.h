// Points and rectangles for 2D drawing. Units depend on the context: virtual canvas units for layout,
// screen pixels after Canvas::ToScreen.

#pragma once

namespace parallax::render
{
    struct Vec2
    {
        float x = 0.0f;
        float y = 0.0f;
    };

    struct Rect
    {
        float left = 0.0f;
        float top = 0.0f;
        float right = 0.0f;
        float bottom = 0.0f;

        // A rectangle from its top-left corner and size.
        static constexpr Rect FromSize(float x, float y, float width, float height)
        {
            return {x, y, x + width, y + height};
        }

        constexpr float Width() const
        {
            return right - left;
        }

        constexpr float Height() const
        {
            return bottom - top;
        }

        // The same rectangle shrunk by `amount` on every side; a negative amount grows it.
        constexpr Rect Inset(float amount) const
        {
            return {left + amount, top + amount, right - amount, bottom - amount};
        }
    };
}
