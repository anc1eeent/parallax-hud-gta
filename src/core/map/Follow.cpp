#include "core/map/Follow.h"

#include <algorithm>
#include <cmath>

namespace parallax::map
{
    namespace
    {
        constexpr float kRadians = 3.14159265f / 180.0f;

        // How far below the middle of the picture the player is, as a part of its half.
        constexpr float kPlayerBelow = 0.42f;
        constexpr float kFootDistance = 250.0f;
        constexpr float kSlowDistance = 310.0f;
        constexpr float kFastDistance = 560.0f;
        constexpr float kFastSpeed = 50.0f; // 180 km/h
        constexpr float kLowDistance = 600.0f; // of an aircraft near the ground
        constexpr float kHighDistance = 1500.0f;
        constexpr float kGroundTilt = 45.0f * kRadians;
        constexpr float kAirTilt = 30.0f * kRadians;

        // The part of the remaining way in a second, as the power of e.
        constexpr float kFollowZoom = 1.3f;
        constexpr float kFollowGround = 7.0f;
        constexpr float kFollowClimb = 5.0f;
        constexpr float kFollowDescent = 1.6f; // slower, because the next tower may be near

        constexpr float kCut = 150.0f; // meters in one frame

        float DistanceFor(const Followed& player, float height)
        {
            switch (player.travel)
            {
            case Travel::Driving:
                return std::lerp(kSlowDistance, kFastDistance, std::clamp(player.speed / kFastSpeed, 0.0f, 1.0f));
            case Travel::Flying:
                return std::clamp(kLowDistance + height * 1.3f, kLowDistance, kHighDistance);
            default:
                return kFootDistance;
            }
        }

        // How far the camera looks ahead of the player, so that the player is in the lower part of the picture. The climb
        // makes the camera look down more steeply.
        float Ahead(const View& view, float climb)
        {
            const float height = std::cos(view.tilt) * view.distance + climb;
            const float back = std::sin(view.tilt) * view.distance;
            const float below = std::atan(kPlayerBelow * std::tan(kFieldOfView * 0.5f));
            return back - height * std::tan(std::atan2(back, height) - below);
        }
    }

    void FollowMotion::Update(const Followed& player, float seconds, const Heights& heights)
    {
        const bool cut = fresh_ || std::hypot(player.place.x - place_.x, player.place.y - place_.y) > kCut;
        fresh_ = false;
        place_ = player.place;
        const auto follow = [&](float& value, float target, float pace)
        { value = cut ? target : std::lerp(value, target, 1.0f - std::exp(-seconds * pace)); };

        const float surface = heights.surface.At(player.place.x, player.place.y);
        const bool flying = player.travel == Travel::Flying;
        follow(view_.distance, DistanceFor(player, std::max(player.place.z - surface, 0.0f)), kFollowZoom);
        follow(view_.tilt, flying ? kAirTilt : kGroundTilt, kFollowZoom);
        follow(ground_, flying ? surface : player.place.z, kFollowGround);
        view_.turn = player.turn;

        const auto aim = [&]
        {
            const float ahead = Ahead(view_, climb_);
            view_.x = player.place.x + std::sin(view_.turn) * ahead;
            view_.y = player.place.y + std::cos(view_.turn) * ahead;
        };
        aim();
        const float climb = ClimbOver(view_, ground_, heights);
        follow(climb_, climb, climb > climb_ ? kFollowClimb : kFollowDescent);
        aim();
    }

    Camera FollowMotion::MakeCamera(float aspect) const
    {
        return map::MakeCamera(view_, ground_, aspect, climb_);
    }
}
