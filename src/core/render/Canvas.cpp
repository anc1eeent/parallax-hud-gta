#include "core/render/Canvas.h"

#include <algorithm>
#include <cmath>

namespace parallax::render
{
    namespace
    {
        // How far along each axis an anchor sits: 0 = left/top, 0.5 = center, 1 = right/bottom.
        Vec2 AnchorFraction(Anchor anchor)
        {
            switch (anchor)
            {
            case Anchor::TopLeft:     return {0.0f, 0.0f};
            case Anchor::Top:         return {0.5f, 0.0f};
            case Anchor::TopRight:    return {1.0f, 0.0f};
            case Anchor::Left:        return {0.0f, 0.5f};
            case Anchor::Center:      return {0.5f, 0.5f};
            case Anchor::Right:       return {1.0f, 0.5f};
            case Anchor::BottomLeft:  return {0.0f, 1.0f};
            case Anchor::Bottom:      return {0.5f, 1.0f};
            case Anchor::BottomRight: return {1.0f, 1.0f};
            }
            return {0.0f, 0.0f};
        }
    }

    Canvas::Canvas(float screenWidth, float screenHeight)
    {
        if (screenWidth <= 0.0f || screenHeight <= 0.0f)
        {
            return; // Keep the 1:1 reference canvas rather than dividing by zero.
        }

        // The smaller of the two ratios makes the whole reference area fit; the other axis gets extra room.
        scale_ = std::min(screenWidth / kReferenceWidth, screenHeight / kReferenceHeight);
        width_ = screenWidth / scale_;
        height_ = screenHeight / scale_;
    }

    Vec2 Canvas::AnchorPoint(Anchor anchor) const
    {
        const Vec2 fraction = AnchorFraction(anchor);
        return {width_ * fraction.x, height_ * fraction.y};
    }

    Vec2 Canvas::Place(Anchor anchor, Vec2 offset) const
    {
        const Vec2 point = AnchorPoint(anchor);
        return {point.x + offset.x, point.y + offset.y};
    }

    Rect Canvas::Place(Anchor anchor, Vec2 offset, Vec2 size) const
    {
        // The anchor fraction also says which point of the rectangle is pinned: its top-left corner for
        // TopLeft, its center for Center, its bottom-right corner for BottomRight, and so on.
        const Vec2 fraction = AnchorFraction(anchor);
        const Vec2 pinned = Place(anchor, offset);
        const float left = pinned.x - size.x * fraction.x;
        const float top = pinned.y - size.y * fraction.y;
        return Rect::FromSize(left, top, size.x, size.y);
    }

    Vec2 Canvas::ToScreen(Vec2 point) const
    {
        return {point.x * scale_, point.y * scale_};
    }

    Rect Canvas::ToScreen(const Rect& rect) const
    {
        return {std::round(rect.left * scale_), std::round(rect.top * scale_), std::round(rect.right * scale_),
                std::round(rect.bottom * scale_)};
    }
}
