#include "core/map/Camera.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>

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
        // From high above the whole map fits on the screen, so the camera stays this near to the middle there, or
        // half of the picture would be sea. That middle lies a little north of the real one, because the bar at the
        // top of the screen hides a part of the map.
        constexpr float kEdgeFromFarthest = 250.0f;
        constexpr float kNorthFromFarthest = 340.0f;
        constexpr float kWholeEdgeBelow = 2000.0f; // the distance at which the whole map can be reached
        // Nothing on the ground is higher: Mount Chiliad has 526 m.
        constexpr float kHighest = 600.0f;
        // The view covers this part of its remaining way in a second (as the power of e).
        constexpr float kFollow = 9.0f;
        // The same for the measured speed of a drag.
        constexpr float kFollowDrag = 25.0f;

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

        // From 0 where the whole map can be reached to 1 at the farthest distance.
        float FarPart(float distance)
        {
            return std::clamp((distance - kWholeEdgeBelow) / (kFarthest - kWholeEdgeBelow), 0.0f, 1.0f);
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
        FaceNorth();
        target_.distance = distance;
        MoveTarget(x, y);
    }

    void CameraMotion::FaceNorth()
    {
        current_.turn = std::remainder(current_.turn, 2.0f * std::numbers::pi_v<float>);
        target_.turn = 0.0f;
    }

    void CameraMotion::MoveTarget(float x, float y)
    {
        const float part = FarPart(target_.distance);
        const float edge = std::lerp(kEdge, kEdgeFromFarthest, part);
        const float middle = kNorthFromFarthest * part;
        target_.x = std::clamp(x, -edge, edge);
        target_.y = std::clamp(y, middle - edge, middle + edge);
    }

    void CameraMotion::Zoom(float amount, ScreenPoint cursor, float aspect, const Heights& heights)
    {
        const float distance = std::clamp(target_.distance * std::exp(amount), kNearest, kFarthest);
        if (distance == target_.distance)
        {
            return;
        }
        // Everything is measured at the end of the way, where the camera will come to rest.
        const auto aim = [&]
        {
            target_.tilt = flat_ ? 0.0f : TiltFor(target_.distance);
            return MakeCamera(target_, heights.ground.At(target_.x, target_.y), aspect, heights);
        };
        const Vector place = PickGround(aim(), cursor, heights.ground);
        target_.distance = distance;
        // Moving the camera changes the height that it looks at, and so the picture, a little. More rounds correct
        // that. On the steepest slopes a round can make it worse, so the best one counts.
        constexpr int kRounds = 6;
        constexpr float kCorrection = 0.7f; // of the rest, after the first round
        View best = target_;
        float leastError = std::numeric_limits<float>::max();
        for (int i = 0; i <= kRounds; ++i)
        {
            const Vector now = PointAtHeight(aim(), cursor, place.z);
            const float x = place.x - now.x;
            const float y = place.y - now.y;
            const float error = std::hypot(x, y);
            if (error < leastError)
            {
                leastError = error;
                best = target_;
            }
            const float part = i == 0 ? 1.0f : kCorrection;
            MoveTarget(target_.x + x * part, target_.y + y * part);
        }
        target_ = best;
    }

    void CameraMotion::Pan(float right, float up)
    {
        const float sy = std::sin(current_.turn);
        const float cy = std::cos(current_.turn);
        MoveTarget(target_.x + right * cy + up * sy, target_.y - right * sy + up * cy);
    }

    void CameraMotion::Drag(const Vector& place, ScreenPoint cursor, float seconds, float aspect, const Heights& heights)
    {
        const Vector now = PointAtHeight(MakeCamera(current_, ground_, aspect, heights), cursor, place.z);
        const float x = current_.x;
        const float y = current_.y;
        MoveTarget(x + place.x - now.x, y + place.y - now.y);
        // The map sticks to the cursor, so the view doesn't lag behind here.
        current_.x = target_.x;
        current_.y = target_.y;

        const float follow = 1.0f - std::exp(-seconds * kFollowDrag);
        const float length = std::max(seconds, 0.001f);
        dragSpeedX_ = std::lerp(dragSpeedX_, (current_.x - x) / length, follow);
        dragSpeedY_ = std::lerp(dragSpeedY_, (current_.y - y) / length, follow);
    }

    void CameraMotion::Release()
    {
        // The view starts towards a target with this speed when it is so far away.
        MoveTarget(current_.x + dragSpeedX_ / kFollow, current_.y + dragSpeedY_ / kFollow);
        dragSpeedX_ = 0.0f;
        dragSpeedY_ = 0.0f;
    }

    void CameraMotion::Turn(float angle)
    {
        if (!flat_)
        {
            target_.turn += angle;
        }
    }

    void CameraMotion::SetFlat(bool flat)
    {
        flat_ = flat;
        if (flat)
        {
            FaceNorth();
        }
    }

    void CameraMotion::Update(float seconds, const Heights& heights)
    {
        const float follow = 1.0f - std::exp(-seconds * kFollow);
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

    // The camera never passes through a tower or a hill: it climbs over them and keeps looking at the same place. The grid
    // of obstacles has wide slopes around everything tall, so the climb starts early and goes smoothly.
    float ClimbOver(const View& view, float ground, const Heights& heights)
    {
        const float back = std::sin(view.tilt) * view.distance;
        const float height = ground + std::cos(view.tilt) * view.distance;
        const float obstacle = heights.obstacles.At(view.x - std::sin(view.turn) * back, view.y - std::cos(view.turn) * back);
        return std::max(obstacle + kClearance - height, 0.0f);
    }

    Camera MakeCamera(const View& view, float ground, float aspect, const Heights& heights)
    {
        return MakeCamera(view, ground, aspect, ClimbOver(view, ground, heights));
    }

    Camera MakeCamera(const View& view, float ground, float aspect, float climb)
    {
        const float st = std::sin(view.tilt);
        const float ct = std::cos(view.tilt);
        const float sy = std::sin(view.turn);
        const float cy = std::cos(view.turn);
        const Vector target{view.x, view.y, ground};
        Camera camera{};
        camera.eye = {view.x - sy * st * view.distance, view.y - cy * st * view.distance,
                      ground + ct * view.distance + climb};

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

    namespace
    {
        // Along a line of sight, one meter down at a time.
        struct Sight
        {
            float x, y; // the way per meter
        };

        Sight SightThrough(const Camera& camera, ScreenPoint point)
        {
            // The projection matrix holds how much a point ahead moves on the screen per meter to the side.
            const float right = point.x / camera.projection[0];
            const float up = point.y / camera.projection[5];
            const Vector way{camera.forward.x + camera.right.x * right + camera.up.x * up,
                             camera.forward.y + camera.right.y * right + camera.up.y * up,
                             camera.forward.z + camera.right.z * right + camera.up.z * up};
            // The camera always looks down so far that even the top of the screen shows the ground.
            const float down = std::max(-way.z, 0.01f);
            return {way.x / down, way.y / down};
        }
    }

    Vector PointAtHeight(const Camera& camera, ScreenPoint point, float height)
    {
        const Sight sight = SightThrough(camera, point);
        const float down = camera.eye.z - height;
        return {camera.eye.x + sight.x * down, camera.eye.y + sight.y * down, height};
    }

    Vector PickGround(const Camera& camera, ScreenPoint point, const HeightGrid& ground)
    {
        const Sight sight = SightThrough(camera, point);
        const auto at = [&](float height)
        {
            const float down = camera.eye.z - height;
            return Vector{camera.eye.x + sight.x * down, camera.eye.y + sight.y * down, height};
        };
        const auto below = [&](const Vector& place) { return place.z <= ground.At(place.x, place.y); };

        // Down the line of sight in even steps until it is under the ground, then back and forth to the surface.
        constexpr int kSteps = 150;
        constexpr int kCorrections = 12;
        float above = std::min(camera.eye.z, kHighest);
        const float step = above / kSteps;
        for (int i = 0; i < kSteps; ++i)
        {
            if (!below(at(above - step)))
            {
                above -= step;
                continue;
            }
            float under = above - step;
            for (int j = 0; j < kCorrections; ++j)
            {
                const float middle = (above + under) * 0.5f;
                (below(at(middle)) ? under : above) = middle;
            }
            return at(under);
        }
        return at(0.0f);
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
