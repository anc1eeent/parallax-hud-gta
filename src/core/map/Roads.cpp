#include "core/map/Roads.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <queue>
#include <ranges>
#include <utility>

namespace parallax::map
{
    namespace
    {
        // How much longer a road counts. Against a one-way road only where nothing else leads out, which happens at
        // the edges of the network.
        constexpr float kWrongWay = 8.0f;
        constexpr float kNotDrawn = 1.6f;

        constexpr std::uint32_t kNone = std::numeric_limits<std::uint32_t>::max();

        float Distance(const Vector& a, const Vector& b)
        {
            return std::hypot(a.x - b.x, a.y - b.y, a.z - b.z);
        }
    }

    Roads::Roads(std::vector<Vector> junctions, std::vector<Road> roads, std::vector<Vector> points)
        : junctions_(std::move(junctions)), roads_(std::move(roads)), points_(std::move(points))
    {
        const std::size_t count = junctions_.size();
        const bool sound = std::ranges::all_of(roads_, [&](const Road& road)
                                               { return road.from < count && road.to < count && road.pointCount >= 2 &&
                                                        road.firstPoint <= points_.size() &&
                                                        road.pointCount <= points_.size() - road.firstPoint; });
        if (!sound)
        {
            roads_.clear();
        }
        // Counted first, then put in their places.
        firstExit_.assign(count + 1, 0);
        for (const Road& road : roads_)
        {
            ++firstExit_[road.from + 1];
            ++firstExit_[road.to + 1];
        }
        for (std::size_t i = 0; i < count; ++i)
        {
            firstExit_[i + 1] += firstExit_[i];
        }
        exits_.resize(roads_.size() * 2);
        std::vector<std::uint32_t> next(firstExit_.begin(), firstExit_.end());
        for (std::uint32_t i = 0; i < roads_.size(); ++i)
        {
            exits_[next[roads_[i].from]++] = {i, true};
            exits_[next[roads_[i].to]++] = {i, false};
        }
        FindNetworks();
    }

    void Roads::FindNetworks()
    {
        networks_.assign(roads_.size(), kNone);
        std::vector<std::uint32_t> open;
        for (std::uint32_t i = 0; i < roads_.size(); ++i)
        {
            if (networks_[i] != kNone)
            {
                continue;
            }
            const std::uint32_t network = networkCount_++;
            networks_[i] = network;
            open.push_back(i);
            while (!open.empty())
            {
                const Road& road = roads_[open.back()];
                open.pop_back();
                for (const std::uint32_t junction : {road.from, road.to})
                {
                    for (std::uint32_t j = firstExit_[junction]; j < firstExit_[junction + 1]; ++j)
                    {
                        const std::uint32_t neighbor = exits_[j].road;
                        if (networks_[neighbor] == kNone)
                        {
                            networks_[neighbor] = network;
                            open.push_back(neighbor);
                        }
                    }
                }
            }
        }
    }

    float Roads::Cost(const Road& road, bool forth) const
    {
        const bool allowed = (road.flags & (forth ? kForth : kBack)) != 0;
        return (allowed ? 1.0f : kWrongWay) * ((road.flags & kDrawn) != 0 ? 1.0f : kNotDrawn);
    }

    std::vector<Roads::NearSpot> Roads::FindSpots(const Vector& place) const
    {
        std::vector<NearSpot> spots(networkCount_, {{}, std::numeric_limits<float>::max()});
        for (std::uint32_t i = 0; i < roads_.size(); ++i)
        {
            const Road& road = roads_[i];
            NearSpot& nearest = spots[networks_[i]];
            const float weight = (road.flags & kDrawn) != 0 ? 1.0f : kNotDrawn;
            float along = 0.0f;
            for (std::uint32_t j = 0; j + 1 < road.pointCount; ++j)
            {
                const Vector& a = points_[road.firstPoint + j];
                const Vector& b = points_[road.firstPoint + j + 1];
                const Vector way{b.x - a.x, b.y - a.y, b.z - a.z};
                const float square = way.x * way.x + way.y * way.y + way.z * way.z;
                const float reach = (place.x - a.x) * way.x + (place.y - a.y) * way.y + (place.z - a.z) * way.z;
                const float part = square > 0.0f ? std::clamp(reach / square, 0.0f, 1.0f) : 0.0f;
                const Vector here{a.x + way.x * part, a.y + way.y * part, a.z + way.z * part};
                const float distance = Distance(here, place) * weight;
                const float length = std::sqrt(square);
                if (distance < nearest.distance)
                {
                    nearest = {{i, j, here, along + length * part}, distance};
                }
                along += length;
            }
        }
        return spots;
    }

    void Roads::Append(Route& route, std::uint32_t index, bool forth, const Spot* start, const Spot* end) const
    {
        const auto add = [&route](const Vector& place)
        {
            if (!route.points.empty())
            {
                route.length += Distance(route.points.back(), place);
            }
            route.points.push_back(place);
        };
        const Road& road = roads_[index];
        const auto point = [&](int i) -> const Vector& { return points_[road.firstPoint + static_cast<std::uint32_t>(i)]; };
        const int last = static_cast<int>(road.pointCount) - 1;
        if (start)
        {
            add(start->place);
        }
        if (forth)
        {
            const int stop = end ? static_cast<int>(end->segment) : last;
            for (int i = start ? static_cast<int>(start->segment) + 1 : 0; i <= stop; ++i)
            {
                add(point(i));
            }
        }
        else
        {
            const int stop = end ? static_cast<int>(end->segment) + 1 : 0;
            for (int i = start ? static_cast<int>(start->segment) : last; i >= stop; --i)
            {
                add(point(i));
            }
        }
        if (end)
        {
            add(end->place);
        }
    }

    // The A* algorithm: from the start it always goes on at the junction that promises the shortest way, if the rest of
    // it were a straight line.
    std::optional<Route> Roads::FindRoute(const Vector& from, const Vector& to) const
    {
        if (roads_.empty())
        {
            return std::nullopt;
        }
        // Both ends have to be in one network: the one that is the nearest to both places together.
        const std::vector<NearSpot> starts = FindSpots(from);
        const std::vector<NearSpot> ends = FindSpots(to);
        std::size_t network = 0;
        for (std::size_t i = 1; i < starts.size(); ++i)
        {
            if (starts[i].distance + ends[i].distance < starts[network].distance + ends[network].distance)
            {
                network = i;
            }
        }
        const Spot* const start = &starts[network].spot;
        const Spot* const end = &ends[network].spot;

        struct Step
        {
            float cost = std::numeric_limits<float>::max(); // from the start
            std::uint32_t before = kNone;                   // the junction, or none at the start
            Exit exit{kNone, true};                         // the road that led here
        };
        std::vector<Step> steps(junctions_.size());
        using Promise = std::pair<float, std::uint32_t>; // the cost of the whole way, and the junction
        std::priority_queue<Promise, std::vector<Promise>, std::greater<>> open;
        const auto visit = [&](std::uint32_t junction, float cost, std::uint32_t before, Exit exit)
        {
            if (cost < steps[junction].cost)
            {
                steps[junction] = {cost, before, exit};
                open.emplace(cost + Distance(junctions_[junction], end->place), junction);
            }
        };

        const Road& first = roads_[start->road];
        const Road& last = roads_[end->road];
        visit(first.to, std::max(first.length - start->along, 0.0f) * Cost(first, true), kNone, {start->road, true});
        visit(first.from, start->along * Cost(first, false), kNone, {start->road, false});
        const float endForth = end->along * Cost(last, true);
        const float endBack = std::max(last.length - end->along, 0.0f) * Cost(last, false);

        // The best way to the end so far: from one of the junctions of its road, or along that road only.
        float best = std::numeric_limits<float>::max();
        std::uint32_t bestJunction = kNone;
        bool bestForth = true;
        if (start->road == end->road)
        {
            bestForth = end->along >= start->along;
            best = std::abs(end->along - start->along) * Cost(first, bestForth);
        }
        while (!open.empty())
        {
            const auto [promised, junction] = open.top();
            open.pop();
            if (promised >= best)
            {
                break;
            }
            const float cost = steps[junction].cost;
            if (promised > cost + Distance(junctions_[junction], end->place) + 0.01f)
            {
                continue; // a shorter way has been found since
            }
            if (junction == last.from && cost + endForth < best)
            {
                best = cost + endForth;
                bestJunction = junction;
                bestForth = true;
            }
            if (junction == last.to && cost + endBack < best)
            {
                best = cost + endBack;
                bestJunction = junction;
                bestForth = false;
            }
            for (std::uint32_t i = firstExit_[junction]; i < firstExit_[junction + 1]; ++i)
            {
                const Exit exit = exits_[i];
                const Road& road = roads_[exit.road];
                visit(exit.forth ? road.to : road.from, cost + road.length * Cost(road, exit.forth), junction, exit);
            }
        }
        if (best == std::numeric_limits<float>::max())
        {
            return std::nullopt;
        }

        Route route;
        if (bestJunction == kNone)
        {
            Append(route, start->road, bestForth, start, end);
            return route;
        }
        std::vector<Exit> way; // from the end to the start
        for (std::uint32_t junction = bestJunction; junction != kNone; junction = steps[junction].before)
        {
            way.push_back(steps[junction].exit);
        }
        Append(route, way.back().road, way.back().forth, start, nullptr);
        for (const Exit& exit : way | std::views::reverse)
        {
            const std::uint32_t junction = exit.forth ? roads_[exit.road].to : roads_[exit.road].from;
            constexpr std::uint32_t kChoice = 3; // roads, with the one that led here
            if (firstExit_[junction + 1] - firstExit_[junction] >= kChoice)
            {
                route.junctions.push_back(junctions_[junction]);
            }
        }
        for (auto exit = way.rbegin() + 1; exit != way.rend(); ++exit)
        {
            Append(route, exit->road, exit->forth, nullptr, nullptr);
        }
        Append(route, end->road, bestForth, nullptr, end);
        return route;
    }
}
