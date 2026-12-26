// Where the places of the world are on the canvas.

#pragma once

#include <cmath>
#include <optional>

#include "core/map/Camera.h"
#include "core/render/Canvas.h"
#include "core/render/Geometry.h"

namespace parallax::sa
{
    class Projection
    {
    public:
        Projection(const map::Camera& camera, const render::Canvas& canvas)
            : camera_(camera), canvas_(canvas)
        {
        }

        // Nothing if the place is behind the camera or more than `margin` outside of the canvas.
        std::optional<render::Vec2> Place(float x, float y, float z, float margin = 0.0f) const
        {
            const auto [sx, sy, sz, w] = map::Project(camera_, x, y, z);
            if (w <= 0.0f)
            {
                return std::nullopt;
            }
            const render::Vec2 place{(sx / w * 0.5f + 0.5f) * canvas_.Width(), (0.5f - sy / w * 0.5f) * canvas_.Height()};
            const bool inside = place.x >= -margin && place.x <= canvas_.Width() + margin && place.y >= -margin &&
                                place.y <= canvas_.Height() + margin;
            return inside ? std::optional(place) : std::nullopt;
        }

        // How long a meter is on the canvas, from left to right, at the place that the camera looks at.
        float UnitsPerMeter() const
        {
            return canvas_.Height() * 0.5f / (camera_.distance * std::tan(map::kFieldOfView * 0.5f));
        }

        // How far the camera is from that place, in meters.
        float Distance() const
        {
            return camera_.distance;
        }

    private:
        const map::Camera& camera_;
        const render::Canvas& canvas_;
    };
}
