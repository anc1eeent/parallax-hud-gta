#include "games/sa/bake/RoadGraph.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <map>
#include <utility>

#include "core/bake/PointIndex.h"

namespace parallax::sa::baker
{
    namespace
    {
        // A place on one of the lines, near a node.
        struct Spot
        {
            std::uint32_t line;
            std::uint32_t point;
            float distance; // heights count more
        };

        float LengthOf(const std::vector<Vec3>& points)
        {
            float length = 0.0f;
            for (std::size_t i = 1; i < points.size(); ++i)
            {
                length += Length(points[i] - points[i - 1]);
            }
            return length;
        }

        // Leaves out points that change the course by less than the error, as Douglas and Peucker do. Heights count less.
        std::vector<Vec3> Simplified(const std::vector<Vec3>& points)
        {
            constexpr float kError = 0.45f; // meters
            constexpr float kHeights = 0.6f;
            std::vector<std::uint8_t> isKept(points.size());
            isKept.front() = isKept.back() = 1;
            std::vector<std::pair<std::size_t, std::size_t>> open{{0, points.size() - 1}};
            while (!open.empty())
            {
                const auto [first, last] = open.back();
                open.pop_back();
                const Vec3 course = points[last] - points[first];
                const float square = Dot(course, course);
                std::size_t farthest = first;
                float largest = kError;
                for (std::size_t i = first + 1; i < last; ++i)
                {
                    const Vec3 offset = points[i] - points[first];
                    const float share = square > 1e-9f ? std::clamp(Dot(offset, course) / square, 0.0f, 1.0f) : 0.0f;
                    Vec3 error = offset - course * share;
                    error.z *= kHeights;
                    if (Length(error) > largest)
                    {
                        largest = Length(error);
                        farthest = i;
                    }
                }
                if (farthest != first)
                {
                    isKept[farthest] = 1;
                    open.emplace_back(first, farthest);
                    open.emplace_back(farthest, last);
                }
            }
            std::vector<Vec3> result;
            for (std::size_t i = 0; i < points.size(); ++i)
            {
                if (isKept[i] != 0)
                {
                    result.push_back(points[i]);
                }
            }
            return result;
        }

        class GraphMaker
        {
        public:
            GraphMaker(const files::RoadNetwork& network, const std::vector<RoadLine>& lines)
                : nodes_(network.nodes), lines_(lines), neighbors_(network.nodes.size()), places_(network.nodes.size()),
                  spots_(network.nodes.size())
            {
                FindSpots();
                constexpr float kSky = 600.0f; // the airfield of a mission lies up there
                for (const files::RoadLink& link : network.links)
                {
                    if ((link.forth > 0 || link.back > 0) && nodes_[link.first].position.z < kSky &&
                        nodes_[link.second].position.z < kSky)
                    {
                        const auto number = static_cast<std::uint32_t>(links_.size());
                        neighbors_[link.first].push_back({link.second, number});
                        neighbors_[link.second].push_back({link.first, number});
                        links_.push_back(MakeLink(link));
                    }
                }
            }

            bake::RoadGraph Make()
            {
                std::vector<Way> ways;
                for (std::uint32_t node = 0; node < nodes_.size(); ++node)
                {
                    if (!neighbors_[node].empty() && IsJunction(node))
                    {
                        for (const Neighbor& neighbor : neighbors_[node])
                        {
                            if (!links_[neighbor.link].isUsed)
                            {
                                ways.push_back(Walk(node, neighbor));
                            }
                        }
                    }
                }
                // Only circles without a junction are left.
                for (const Link& link : links_)
                {
                    if (!link.isUsed)
                    {
                        const std::vector<Neighbor>& neighbors = neighbors_[link.first];
                        ways.push_back(Walk(link.first, *std::ranges::find(neighbors, link.second, &Neighbor::node)));
                    }
                }
                return Pack(ways);
            }

        private:
            struct Neighbor
            {
                std::uint32_t node;
                std::uint32_t link;
            };

            struct Link
            {
                std::uint32_t first;
                std::uint32_t second;
                bool forth;
                bool back;
                bool isDrawn; // it follows a line of the map
                std::vector<Vec3> points;
                bool isUsed = false;
            };

            // Links one after the other, up to the next junction.
            struct Way
            {
                std::uint32_t from;
                std::uint32_t to;
                bool forth;
                bool back;
                bool isDrawn;
                std::vector<Vec3> points;
            };

            void FindSpots()
            {
                constexpr float kReach = 14.0f;
                constexpr float kHeights = 1.5f;
                std::vector<Vec3> points;
                std::vector<std::pair<std::uint32_t, std::uint32_t>> owners; // the line of each point, and its number there
                for (std::uint32_t line = 0; line < lines_.size(); ++line)
                {
                    if (lines_[line].kind != RoadKind::Rail)
                    {
                        for (std::uint32_t i = 0; i < lines_[line].Size(); ++i)
                        {
                            points.push_back(lines_[line].points[i]);
                            owners.emplace_back(line, i);
                        }
                    }
                }
                const bake::PointIndex index(std::move(points));
                for (std::size_t node = 0; node < nodes_.size(); ++node)
                {
                    const Vec3& at = nodes_[node].position;
                    std::vector<Spot>& spots = spots_[node];
                    index.ForEachWithin(at, kReach, [&](std::uint32_t i, float)
                    {
                        const Vec3 offset = index.Points()[i] - at;
                        if (Length(offset) <= kReach)
                        {
                            const auto& [line, place] = owners[i];
                            spots.push_back({line, place, Length({offset.x, offset.y, offset.z * kHeights})});
                        }
                    });
                    std::ranges::stable_sort(spots, {}, &Spot::distance);
                    places_[node] = spots.empty() ? at : lines_[spots[0].line].points[spots[0].point];
                    // The nearest place of each line is enough.
                    std::vector<Spot> nearest;
                    for (const Spot& spot : spots)
                    {
                        if (std::ranges::find(nearest, spot.line, &Spot::line) == nearest.end())
                        {
                            nearest.push_back(spot);
                        }
                    }
                    spots = std::move(nearest);
                }
            }

            // The course of a link: along the line of the map that fits best, or straight if there is none.
            Link MakeLink(const files::RoadLink& link) const
            {
                Link result{link.first, link.second, link.forth > 0, link.back > 0, false, {}};
                const float distance = Length(nodes_[link.first].position - nodes_[link.second].position);
                float best = 14.0f + 0.3f * distance;
                for (const Spot& start : spots_[link.first])
                {
                    const auto end = std::ranges::find(spots_[link.second], start.line, &Spot::line);
                    if (end == spots_[link.second].end())
                    {
                        continue;
                    }
                    const std::vector<Vec3>& line = lines_[start.line].points;
                    std::vector<Vec3> course(line.begin() + std::min(start.point, end->point),
                                             line.begin() + std::max(start.point, end->point) + 1);
                    const float score = start.distance + end->distance + 0.5f * std::fabs(LengthOf(course) - distance);
                    if (score < best)
                    {
                        best = score;
                        result.isDrawn = true;
                        if (start.point > end->point)
                        {
                            std::ranges::reverse(course);
                        }
                        result.points = std::move(course);
                    }
                }
                if (result.points.size() < 2)
                {
                    result.points = {places_[link.first], places_[link.second]};
                }
                return result;
            }

            // Which directions a link allows for somebody who comes from a node.
            std::pair<bool, bool> DirectionsFrom(std::uint32_t node, const Link& link) const
            {
                return link.first == node ? std::pair{link.forth, link.back} : std::pair{link.back, link.forth};
            }

            // A place where one can turn, or where the road changes.
            bool IsJunction(std::uint32_t node) const
            {
                if (neighbors_[node].size() != 2)
                {
                    return true;
                }
                const Link& in = links_[neighbors_[node][0].link];
                const Link& out = links_[neighbors_[node][1].link];
                const auto [toNode, fromNode] = DirectionsFrom(neighbors_[node][0].node, in);
                return std::pair{toNode, fromNode} != DirectionsFrom(node, out) || in.isDrawn != out.isDrawn;
            }

            Way Walk(std::uint32_t start, Neighbor next)
            {
                const Link& first = links_[next.link];
                const auto [forth, back] = DirectionsFrom(start, first);
                Way way{start, start, forth, back, first.isDrawn, {}};
                while (true)
                {
                    Link& link = links_[next.link];
                    link.isUsed = true;
                    const auto add = [&way](const Vec3& point)
                    {
                        constexpr float kSame = 0.05f; // meters
                        if (way.points.empty() || Length(point - way.points.back()) > kSame)
                        {
                            way.points.push_back(point);
                        }
                    };
                    if (link.first == way.to)
                    {
                        std::for_each(link.points.begin(), link.points.end(), add);
                    }
                    else
                    {
                        std::for_each(link.points.rbegin(), link.points.rend(), add);
                    }
                    way.to = next.node;
                    if (IsJunction(way.to) || way.to == start)
                    {
                        return way;
                    }
                    const std::vector<Neighbor>& neighbors = neighbors_[way.to];
                    next = neighbors[0].link == next.link ? neighbors[1] : neighbors[0];
                    if (links_[next.link].isUsed)
                    {
                        return way;
                    }
                }
            }

            static bake::RoadGraph Pack(const std::vector<Way>& ways)
            {
                // Ends of roads that meet at a junction get one common place there.
                struct Ends
                {
                    Vec3 sum;
                    float count = 0.0f;
                    std::uint32_t number = 0;
                };
                std::map<std::uint32_t, Ends> ends;
                const auto add = [&ends](std::uint32_t node, const Vec3& place)
                {
                    ends[node].sum = ends[node].sum + place;
                    ends[node].count += 1.0f;
                };
                for (const Way& way : ways)
                {
                    add(way.from, way.points.front());
                    add(way.to, way.points.back());
                }
                bake::RoadGraph graph;
                for (auto& [node, end] : ends)
                {
                    end.number = static_cast<std::uint32_t>(graph.junctions.size());
                    graph.junctions.push_back(end.sum * (1.0f / end.count));
                }
                for (const Way& way : ways)
                {
                    std::vector<Vec3> points = Simplified(way.points);
                    if (points.size() < 2)
                    {
                        points.push_back(points.back());
                    }
                    const std::uint32_t flags = (way.forth ? map::kForth : 0u) | (way.back ? map::kBack : 0u) |
                                                (way.isDrawn ? map::kDrawn : 0u);
                    graph.roads.push_back({ends[way.from].number, ends[way.to].number,
                                           static_cast<std::uint32_t>(graph.points.size()),
                                           static_cast<std::uint32_t>(points.size()), flags, LengthOf(way.points)});
                    graph.points.insert(graph.points.end(), points.begin(), points.end());
                }
                return graph;
            }

            const std::vector<files::RoadNode>& nodes_;
            const std::vector<RoadLine>& lines_;
            std::vector<std::vector<Neighbor>> neighbors_;
            std::vector<Link> links_;
            std::vector<Vec3> places_;             // each node, moved onto the nearest line
            std::vector<std::vector<Spot>> spots_; // the lines near each node, the nearest first
        };
    }

    bake::RoadGraph MakeRoadGraph(const files::RoadNetwork& network, const std::vector<RoadLine>& lines)
    {
        return GraphMaker(network, lines).Make();
    }
}
