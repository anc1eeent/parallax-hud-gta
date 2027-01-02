#include "core/map/Guide.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <utility>

namespace parallax::map
{
    namespace
    {
        float Distance(const Vector& a, const Vector& b)
        {
            return std::hypot(a.x - b.x, a.y - b.y, a.z - b.z);
        }

        Vector Between(const Vector& a, const Vector& b, float part)
        {
            return {std::lerp(a.x, b.x, part), std::lerp(a.y, b.y, part), std::lerp(a.z, b.z, part)};
        }

        struct Nearest
        {
            float part;     // of the way from a to b
            float distance; // meters
        };

        Nearest NearestOn(const Vector& a, const Vector& b, const Vector& place)
        {
            const Vector way{b.x - a.x, b.y - a.y, b.z - a.z};
            const float length = way.x * way.x + way.y * way.y + way.z * way.z;
            const float dot = (place.x - a.x) * way.x + (place.y - a.y) * way.y + (place.z - a.z) * way.z;
            const float part = length > 0.0f ? std::clamp(dot / length, 0.0f, 1.0f) : 0.0f;
            return {part, Distance(Between(a, b, part), place)};
        }

        // How far the direction from a to b turns to that from c to d, seen from above: clockwise above zero.
        float AngleBetween(const Vector& a, const Vector& b, const Vector& c, const Vector& d)
        {
            const float before = std::atan2(b.x - a.x, b.y - a.y);
            const float after = std::atan2(d.x - c.x, d.y - c.y);
            return std::remainder(after - before, 2.0f * std::numbers::pi_v<float>);
        }
    }

    void Guide::Start(std::vector<Vector> points, std::span<const Vector> junctions)
    {
        Clear();
        points_ = std::move(points);
        along_.reserve(points_.size());
        float along = 0.0f;
        for (std::size_t i = 0; i < points_.size(); ++i)
        {
            along += i > 0 ? Distance(points_[i - 1], points_[i]) : 0.0f;
            along_.push_back(along);
        }
        if (Empty())
        {
            Clear();
            return;
        }

        // The corners of a route are rounded, so its directions are taken a little before and after a junction.
        constexpr float kNear = 12.0f;
        constexpr float kFar = 22.0f;
        constexpr float kLeastAngle = 32.0f * std::numbers::pi_v<float> / 180.0f;
        constexpr float kReach = 12.0f; // of a junction, in meters
        std::size_t segment = 0;
        for (const Vector& junction : junctions)
        {
            // The junctions come in the order of the route, so the search goes on where the last one was.
            float nearest = kReach;
            std::optional<float> place;
            std::size_t found = segment;
            for (std::size_t i = segment; i + 1 < points_.size(); ++i)
            {
                const auto [part, distance] = NearestOn(points_[i], points_[i + 1], junction);
                if (distance < nearest)
                {
                    nearest = distance;
                    place = std::lerp(along_[i], along_[i + 1], part);
                    found = i;
                }
                else if (place && along_[i] > *place + 2.0f * kReach)
                {
                    break; // the route may come here again much later
                }
            }
            if (!place)
            {
                continue;
            }
            segment = found;
            const float from = std::max(*place - kFar, 0.0f);
            const float to = std::min(*place + kFar, along_.back());
            constexpr float kLeastWay = 5.0f; // that tells a direction
            if (*place - kNear - from < kLeastWay || to - *place - kNear < kLeastWay)
            {
                continue;
            }
            const float angle = AngleBetween(At(from), At(*place - kNear), At(*place + kNear), At(to));
            // Big crossings consist of several junctions; one turn over them is still one turn.
            const bool same = !turns_.empty() && *place - turns_.back().along < kFar && angle * turns_.back().angle > 0.0f;
            if (std::abs(angle) >= kLeastAngle && !same)
            {
                turns_.push_back({*place, angle});
            }
        }
    }

    void Guide::Clear()
    {
        points_.clear();
        along_.clear();
        turns_.clear();
        segment_ = 0;
        passed_ = 0.0f;
    }

    Vector Guide::At(float along) const
    {
        const auto next = std::ranges::upper_bound(along_, along);
        if (next == along_.begin())
        {
            return points_.front();
        }
        if (next == along_.end())
        {
            return points_.back();
        }
        const auto i = static_cast<std::size_t>(next - along_.begin());
        return Between(points_[i - 1], points_[i], (along - along_[i - 1]) / (along_[i] - along_[i - 1]));
    }

    float Guide::Follow(const Vector& player)
    {
        if (Empty())
        {
            return 0.0f;
        }
        // Only the near part counts, because a route can pass the same place twice: over a bridge and under it.
        constexpr float kBack = 40.0f;
        constexpr float kForth = 250.0f;
        const float from = passed_ - kBack;
        const float to = passed_ + kForth;
        while (segment_ > 0 && along_[segment_] > from)
        {
            --segment_;
        }
        float nearest = std::numeric_limits<float>::max();
        std::size_t found = segment_;
        for (std::size_t i = segment_; i + 1 < points_.size() && along_[i] < to; ++i)
        {
            const auto [part, distance] = NearestOn(points_[i], points_[i + 1], player);
            if (distance < nearest)
            {
                nearest = distance;
                passed_ = std::lerp(along_[i], along_[i + 1], part);
                found = i;
            }
        }
        segment_ = found;
        return nearest;
    }

    float Guide::Left() const
    {
        return Empty() ? 0.0f : along_.back() - passed_;
    }

    std::vector<Vector> Guide::Ahead(float meters, float stop) const
    {
        std::vector<Vector> part;
        if (Empty())
        {
            return part;
        }
        const float end = passed_ + meters;
        part.push_back(At(passed_));
        bool stopped = stop <= 0.0f;
        const auto stopBefore = [&](float along)
        {
            if (!stopped && along > passed_ + stop)
            {
                part.push_back(At(passed_ + stop));
                stopped = true;
            }
        };
        std::size_t i = segment_ + 1;
        for (; i < points_.size() && along_[i] < end; ++i)
        {
            if (along_[i] > passed_)
            {
                stopBefore(along_[i]);
                part.push_back(points_[i]);
            }
        }
        if (i < points_.size())
        {
            stopBefore(end);
            part.push_back(At(end));
        }
        return part;
    }

    std::optional<Guide::Turn> Guide::NextTurn() const
    {
        const auto next = std::ranges::find_if(turns_, [this](const Bend& bend) { return bend.along > passed_; });
        return next == turns_.end() ? std::nullopt : std::optional(Turn{next->along - passed_, next->angle});
    }
}
