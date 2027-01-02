#include "games/sa/map/MapRoute.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>

#include "core/map/Outline.h"
#include "core/map/Roads.h"

namespace parallax::sa
{
    namespace
    {
        using map::Vector;

        float Distance(const Vector& a, const Vector& b)
        {
            return std::hypot(a.x - b.x, a.y - b.y, a.z - b.z);
        }

        // Straight over the ground to a place.
        void GoStraight(Way& way, const Vector& to, const map::HeightGrid& ground)
        {
            const Vector from = way.points.back();
            way.length += Distance(from, to);
            const std::vector<Vector> line = map::LayOnGround({{from.x, from.y}, {to.x, to.y}}, false, ground);
            way.points.insert(way.points.end(), line.begin() + 1, line.end() - 1);
            way.points.push_back(to);
        }

        // Turns become curves, as a car would drive them.
        std::vector<Vector> RoundCorners(const std::vector<Vector>& line)
        {
            constexpr float kReach = 11.0f; // of the curve from the corner, in meters
            constexpr int kSteps = 4;
            const auto between = [](const Vector& a, const Vector& b, float part)
            { return Vector{std::lerp(a.x, b.x, part), std::lerp(a.y, b.y, part), std::lerp(a.z, b.z, part)}; };

            std::vector<Vector> result{line.front()};
            for (std::size_t i = 1; i + 1 < line.size(); ++i)
            {
                const Vector& corner = line[i];
                const float before = Distance(line[i - 1], corner);
                const float after = Distance(corner, line[i + 1]);
                const float reach = std::min({kReach, before * 0.5f, after * 0.5f});
                if (reach < 0.5f)
                {
                    result.push_back(corner);
                    continue;
                }
                const Vector from = between(corner, line[i - 1], reach / before);
                const Vector to = between(corner, line[i + 1], reach / after);
                const Vector middle = between(from, to, 0.5f);
                if (Distance(middle, corner) < 0.4f) // almost straight
                {
                    result.push_back(corner);
                    continue;
                }
                for (int step = 0; step <= kSteps; ++step)
                {
                    const float part = static_cast<float>(step) / kSteps;
                    result.push_back(between(between(from, corner, part), between(corner, to, part), part));
                }
            }
            result.push_back(line.back());
            return result;
        }
    }

    Way FindWay(const map::Scene& scene, const Vector& player, float x, float y)
    {
        const map::HeightGrid& ground = scene.heights.surface;
        const Vector goal{x, y, ground.At(x, y)};
        const float direct = Distance(player, goal);

        Way way{{player}, 0.0f, {}};
        if (const std::optional<map::Route> route = scene.roads.FindRoute(player, goal))
        {
            const float toRoad = Distance(player, route->points.front());
            const float fromRoad = Distance(route->points.back(), goal);
            // A road is no help if the way to it is longer than the way to the place itself.
            if (toRoad + fromRoad < direct)
            {
                GoStraight(way, route->points.front(), ground);
                const std::vector<Vector> line = RoundCorners(route->points);
                way.points.insert(way.points.end(), line.begin() + 1, line.end());
                way.length += route->length;
                way.junctions = route->junctions;
            }
        }
        GoStraight(way, goal, ground);
        return way;
    }

    std::vector<map::Line> LinesOf(std::vector<Vector> points)
    {
        constexpr std::uint32_t kColor = 0xFF27DCC0;
        constexpr std::uint32_t kShade = 0xB0123A3C;
        std::vector<map::Line> lines;
        if (!points.empty())
        {
            lines.push_back({points, false, kShade, 8.0f, 0.0f});
            lines.push_back({std::move(points), false, kColor, 5.0f, 0.0f});
        }
        return lines;
    }
}
