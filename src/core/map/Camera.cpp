#include "core/map/Camera.h"

#include <algorithm>
#include <cmath>

namespace parallax::map
{
    namespace
    {
        // The map is flat above the first distance and fully tilted below the second one.
        constexpr float kFlatFrom = 3200.0f;
        constexpr float kTiltedFrom = 550.0f;
        constexpr float kFullTilt = 56.0f * 3.14159265f / 180.0f;
        // The camera stays at least this high above everything near it.
        constexpr float kClearance = 16.0f;
        // The places that the camera can look at end this far from the middle of the map.
        constexpr float kEdge = 3000.0f;

        Vector Cross(const Vector& a, const Vector& b)
        {
            return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
        }

        float Dot(const Vector& a, const Vector& b)
        {
            return a.x * b.x + a.y * b.y + a.z * b.z;
        }

        // The closer the camera, the more it tilts. Even steps of zoom are even steps of the logarithm.
        float TiltFor(float distance)
        {
            const float t = std::clamp(std::log(kFlatFrom / distance) / std::log(kFlatFrom / kTiltedFrom), 0.0f, 1.0f);
            return kFullTilt * t * t * (3.0f - 2.0f * t);
        }

        // The sides of the view follow from the matrix: a point is on the screen while -w <= x <= w,
        // -w <= y <= w and 0 <= z <= w after the projection.
        std::array<Plane, 6> SidesOf(const Matrix& m)
        {
            const auto side = [&m](int column, float sign, float whole)
            {
                const auto part = [&](int row) { return m[row * 4 + column] * sign + m[row * 4 + 3] * whole; };
                return Plane{part(0), part(1), part(2), part(3)};
            };
            return {side(0, 1.0f, 1.0f),  side(0, -1.0f, 1.0f), side(1, 1.0f, 1.0f),
                    side(1, -1.0f, 1.0f), side(2, 1.0f, 0.0f),  side(2, -1.0f, 1.0f)};
        }
    }

    void CameraMotion::JumpTo(float x, float y, float distance, const Heights& heights)
    {
        FlyTo(x, y, distance);
        target_.tilt = flat_ ? 0.0f : TiltFor(distance);
        current_ = target_;
        ground_ = heights.ground.At(x, y);
    }

    void CameraMotion::FlyTo(float x, float y, float distance)
    {
        target_ = {.x = x, .y = y, .distance = distance};
    }

    void CameraMotion::Zoom(float amount)
    {
        target_.distance = std::clamp(target_.distance * std::exp(amount), kNearest, kFarthest);
    }

    void CameraMotion::Pan(float right, float up)
    {
        const float sy = std::sin(current_.turn);
        const float cy = std::cos(current_.turn);
        target_.x = std::clamp(target_.x + right * cy + up * sy, -kEdge, kEdge);
        target_.y = std::clamp(target_.y - right * sy + up * cy, -kEdge, kEdge);
    }

    void CameraMotion::Turn(float angle)
    {
        target_.turn += angle;
    }

    void CameraMotion::SetFlat(bool flat)
    {
        flat_ = flat;
    }

    void CameraMotion::Update(float seconds, const Heights& heights)
    {
        const float follow = 1.0f - std::exp(-seconds * 9.0f);
        target_.tilt = flat_ ? 0.0f : TiltFor(target_.distance);
        current_.x = std::lerp(current_.x, target_.x, follow);
        current_.y = std::lerp(current_.y, target_.y, follow);
        current_.distance = std::exp(std::lerp(std::log(current_.distance), std::log(target_.distance), follow));
        current_.turn = std::lerp(current_.turn, target_.turn, follow);
        current_.tilt = std::lerp(current_.tilt, target_.tilt, follow);
        const float height = heights.ground.At(current_.x, current_.y);
        ground_ = std::lerp(ground_, height, follow);

        // The last bit of the way takes forever and moves nothing on the screen: the camera lands early, and the
        // picture can stay as it is. A pixel is about half a thousandth of the distance.
        constexpr float kLanding = 5e-5f;
        const float left = std::max({std::abs(target_.x - current_.x), std::abs(target_.y - current_.y),
                                     std::abs(target_.distance - current_.distance), std::abs(height - ground_)}) /
                           current_.distance;
        if (std::max({left, std::abs(target_.turn - current_.turn), std::abs(target_.tilt - current_.tilt)}) < kLanding)
        {
            current_ = target_;
            ground_ = heights.ground.At(current_.x, current_.y);
        }
    }

    Camera MakeCamera(const View& view, float ground, float aspect, const Heights& heights)
    {
        const float st = std::sin(view.tilt);
        const float ct = std::cos(view.tilt);
        const float sy = std::sin(view.turn);
        const float cy = std::cos(view.turn);
        const Vector target{view.x, view.y, ground};
        Camera camera{};
        camera.eye = {view.x - sy * st * view.distance, view.y - cy * st * view.distance, ground + ct * view.distance};

        // The camera never passes through a tower or a hill: it climbs over them and keeps looking at the
        // same place. The grid of obstacles has wide slopes around everything tall, so the climb starts early
        // and goes smoothly.
        camera.eye.z = std::max(camera.eye.z, heights.obstacles.At(camera.eye.x, camera.eye.y) + kClearance);

        const Vector look{target.x - camera.eye.x, target.y - camera.eye.y, target.z - camera.eye.z};
        const float length = std::sqrt(Dot(look, look));
        const Vector forward{look.x / length, look.y / length, look.z / length};
        const Vector right{cy, -sy, 0.0f};
        const Vector up = Cross(right, forward);
        camera.right = right;
        camera.up = up;
        camera.forward = forward;
        camera.distance = length;

        camera.view = {
            right.x, up.x, forward.x, 0.0f,
            right.y, up.y, forward.y, 0.0f,
            right.z, up.z, forward.z, 0.0f,
            -Dot(right, camera.eye), -Dot(up, camera.eye), -Dot(forward, camera.eye), 1.0f,
        };
        const float nearPlane = length * 0.04f;
        const float farPlane = length * 4.0f + 6000.0f;
        const float scaleY = 1.0f / std::tan(kFieldOfView * 0.5f);
        const float depth = farPlane / (farPlane - nearPlane);
        camera.projection = {
            scaleY / aspect, 0.0f, 0.0f, 0.0f,
            0.0f, scaleY, 0.0f, 0.0f,
            0.0f, 0.0f, depth, 1.0f,
            0.0f, 0.0f, -nearPlane * depth, 0.0f,
        };
        for (int row = 0; row < 4; ++row)
        {
            for (int column = 0; column < 4; ++column)
            {
                float sum = 0.0f;
                for (int k = 0; k < 4; ++k)
                {
                    sum += camera.view[row * 4 + k] * camera.projection[k * 4 + column];
                }
                camera.combined[row * 4 + column] = sum;
            }
        }
        camera.sides = SidesOf(camera.combined);
        return camera;
    }

    std::array<float, 4> Project(const Camera& camera, float x, float y, float z)
    {
        std::array<float, 4> result{};
        for (int column = 0; column < 4; ++column)
        {
            result[column] = x * camera.combined[column] + y * camera.combined[4 + column] +
                             z * camera.combined[8 + column] + camera.combined[12 + column];
        }
        return result;
    }

    // A tile is out of view when it lies behind one of the sides. One corner is enough to know: the one
    // that lies farthest to the inside.
    bool InView(const Camera& camera, const float (&low)[3], const float (&high)[3])
    {
        for (const Plane& side : camera.sides)
        {
            const float x = side.x > 0.0f ? high[0] : low[0];
            const float y = side.y > 0.0f ? high[1] : low[1];
            const float z = side.z > 0.0f ? high[2] : low[2];
            if (side.x * x + side.y * y + side.z * z + side.w < 0.0f)
            {
                return false;
            }
        }
        return true;
    }
}
