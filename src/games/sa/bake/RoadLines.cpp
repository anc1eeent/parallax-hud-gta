#include "games/sa/bake/RoadLines.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <limits>
#include <numbers>
#include <numeric>
#include <optional>
#include <span>
#include <type_traits>
#include <utility>

#include "core/bake/PointIndex.h"
#include "core/bake/Sets.h"
#include "games/sa/bake/SurfaceFinder.h"

namespace parallax::sa::baker
{
    namespace
    {
        constexpr float kStep = 3.0f; // meters between the points of a line
        constexpr float kUnknown = std::numeric_limits<float>::quiet_NaN();

        // Paved roads that the game has no nodes for, with their widths.
        struct ExtraRoad
        {
            std::vector<Vec3> points;
            float width;
        };

        const std::vector<ExtraRoad>& ExtraRoads()
        {
            static const std::vector<ExtraRoad> roads{
                {{{-424, 2700}, {-409, 2693}, {-392, 2681}, {-373, 2667}}, 11.4f},
                {{{-932, -1399}, {-925, -1414}, {-915, -1445}, {-913.3f, -1465}, {-912.5f, -1490}, {-906, -1526.7f},
                  {-891.7f, -1545}, {-868.3f, -1556}, {-846.7f, -1557.3f}, {-833.3f, -1568.3f}, {-830.7f, -1586.7f},
                  {-833.3f, -1608.3f}, {-860, -1619.3f}, {-906.7f, -1628.7f}, {-936.7f, -1625}, {-958.3f, -1635},
                  {-962.3f, -1660}, {-963.3f, -1693.3f}, {-962.3f, -1719}},
                 8.4f},
                {{{-245, 140}, {-233.3f, 133.3f}, {-210, 115}, {-190, 103.3f}, {-163.3f, 92.3f}, {-133.3f, 83.3f},
                  {-100, 72.3f}, {-86.7f, 69.3f}},
                 7.4f}};
            return roads;
        }

        // A gap in the game's own network that no rule can see: a highway in the desert.
        constexpr Vec3 kGap[] = {{830, 1722, 4}, {813, 1808, 3}};

        // A smooth curve through points, with a new point every three meters.
        std::vector<Vec3> Smooth(std::span<const Vec3> through)
        {
            std::vector<Vec3> points;
            for (std::size_t i = 0; i < through.size(); ++i)
            {
                if (i == 0 || FlatDistance(through[i], through[i - 1]) > 0.5f)
                {
                    points.push_back(through[i]);
                }
            }
            if (points.size() < 2)
            {
                return {};
            }
            std::vector<Vec3> curve;
            if (points.size() == 2)
            {
                const int count = std::max(2, static_cast<int>(FlatDistance(points[0], points[1]) / kStep) + 1);
                for (int i = 0; i < count; ++i)
                {
                    const float share = static_cast<float>(i) / static_cast<float>(count - 1);
                    curve.push_back(points[0] + (points[1] - points[0]) * share);
                }
                return curve;
            }

            // A Catmull-Rom spline. Its time grows with the root of the distance, so it has no loops in tight bends.
            points.insert(points.begin(), points[0] * 2.0f - points[1]);
            points.push_back(points.back() * 2.0f - points[points.size() - 2]);
            std::vector<float> times{0.0f};
            for (std::size_t i = 1; i < points.size(); ++i)
            {
                times.push_back(times.back() + std::max(std::sqrt(FlatDistance(points[i], points[i - 1])), 1e-3f));
            }
            for (std::size_t i = 1; i + 2 < points.size(); ++i)
            {
                const auto blend = [&](const Vec3& a, const Vec3& b, std::size_t from, std::size_t to, float time)
                {
                    const float share = (time - times[from]) / (times[to] - times[from]);
                    return a * (1.0f - share) + b * share;
                };
                const int count = std::max(1, static_cast<int>(std::ceil(FlatDistance(points[i], points[i + 1]) / kStep)));
                for (int j = 0; j < count; ++j)
                {
                    const float time = times[i] + (times[i + 1] - times[i]) * static_cast<float>(j) / static_cast<float>(count);
                    const Vec3 a1 = blend(points[i - 1], points[i], i - 1, i, time);
                    const Vec3 a2 = blend(points[i], points[i + 1], i, i + 1, time);
                    const Vec3 a3 = blend(points[i + 1], points[i + 2], i + 1, i + 2, time);
                    const Vec3 b1 = blend(a1, a2, i - 1, i + 1, time);
                    const Vec3 b2 = blend(a2, a3, i, i + 2, time);
                    curve.push_back(blend(b1, b2, i, i + 1, time));
                }
            }
            curve.push_back(points[points.size() - 2]);
            return curve;
        }

        // Takes the kinks out of a line. Its ends stay in place.
        void Relax(std::vector<Vec3>& points, int times)
        {
            for (int i = 0; i < times; ++i)
            {
                Vec3 before = points[0];
                for (std::size_t j = 1; j + 1 < points.size(); ++j)
                {
                    const Vec3 now = points[j];
                    points[j] = now * 0.5f + (before + points[j + 1]) * 0.25f;
                    before = now;
                }
            }
        }

        float Sum(const std::vector<float>& values, std::size_t first, std::size_t end)
        {
            float sum = 0.0f;
            for (std::size_t i = first; i < end; ++i)
            {
                sum += values[i];
            }
            return sum;
        }

        // The distance from each point to the one before it. 0 for the first.
        std::vector<float> StepsOf(const std::vector<Vec3>& points)
        {
            std::vector<float> steps(points.size());
            for (std::size_t i = 1; i < points.size(); ++i)
            {
                steps[i] = FlatDistance(points[i], points[i - 1]);
            }
            return steps;
        }

        float LengthOf(const std::vector<Vec3>& points)
        {
            const std::vector<float> steps = StepsOf(points);
            return Sum(steps, 0, steps.size());
        }

        // The middle one of every window of values, so single wrong ones disappear.
        std::vector<float> Median(const std::vector<float>& values, int window)
        {
            std::vector<float> result(values.size());
            std::vector<float> sorted(window);
            const int count = static_cast<int>(values.size());
            for (int i = 0; i < count; ++i)
            {
                for (int j = 0; j < window; ++j)
                {
                    sorted[j] = values[std::clamp(i + j - window / 2, 0, count - 1)];
                }
                std::ranges::nth_element(sorted, sorted.begin() + window / 2);
                result[i] = sorted[window / 2];
            }
            return result;
        }

        std::vector<float> Average(const std::vector<float>& values, int window)
        {
            std::vector<float> result(values.size());
            const int count = static_cast<int>(values.size());
            for (int i = 0; i < count; ++i)
            {
                for (int j = 0; j < window; ++j)
                {
                    result[i] += values[std::clamp(i + j - window / 2, 0, count - 1)] / static_cast<float>(window);
                }
            }
            return result;
        }

        // Fills unknown values with a straight line between the known ones beside them.
        void FillBetween(std::vector<float>& values)
        {
            std::size_t last = values.size();
            for (std::size_t i = 0; i < values.size(); ++i)
            {
                if (std::isnan(values[i]))
                {
                    continue;
                }
                for (std::size_t j = last == values.size() ? 0 : last + 1; j < i; ++j)
                {
                    values[j] = last == values.size() ? values[i]
                                                      : std::lerp(values[last], values[i],
                                                                  static_cast<float>(j - last) / static_cast<float>(i - last));
                }
                last = i;
            }
            for (std::size_t j = last + 1; j < values.size(); ++j)
            {
                values[j] = values[last];
            }
        }

        // A line with what is known about it only while it is being made.
        struct Draft
        {
            RoadLine line;
            std::vector<float> tarmac; // the height of the tarmac at each point, if there is any
            std::array<std::vector<float>, 2> reach; // how far the tarmac goes to the left and to the right
        };

        // Turns the network into long lines.
        class LineDrawer
        {
        public:
            explicit LineDrawer(const files::RoadNetwork& network) : nodes_(network.nodes), links_(network.links)
            {
                neighbors_.resize(nodes_.size());
                for (std::uint32_t i = 0; i < links_.size(); ++i)
                {
                    neighbors_[links_[i].first].push_back({links_[i].second, i});
                    neighbors_[links_[i].second].push_back({links_[i].first, i});
                }
            }

            std::vector<Vec3> Junctions() const
            {
                std::vector<Vec3> junctions;
                for (std::size_t i = 0; i < nodes_.size(); ++i)
                {
                    if (neighbors_[i].size() > 2)
                    {
                        junctions.push_back(nodes_[i].position);
                    }
                }
                return junctions;
            }

            std::vector<Draft> Draw()
            {
                FindContinuations();
                std::vector<Draft> drafts;
                std::vector<bool> used(links_.size());
                for (std::uint32_t i = 0; i < links_.size(); ++i)
                {
                    if (used[i])
                    {
                        continue;
                    }
                    used[i] = true;
                    const std::vector<std::uint32_t> forth = Follow(links_[i].first, links_[i].second, used);
                    std::vector<std::uint32_t> stroke = Follow(links_[i].second, links_[i].first, used);
                    std::ranges::reverse(stroke);
                    stroke.resize(stroke.size() - 2);
                    stroke.insert(stroke.end(), forth.begin(), forth.end());
                    DrawStroke(stroke, drafts);
                }
                return drafts;
            }

        private:
            struct Neighbor
            {
                std::uint32_t node;
                std::uint32_t link;
            };

            const files::RoadLink& LinkBetween(std::uint32_t a, std::uint32_t b) const
            {
                const auto found = std::ranges::find(neighbors_[a], b, &Neighbor::node);
                return links_[found->link];
            }

            // The direction from one node to another, seen from above.
            Vec3 Towards(std::uint32_t from, std::uint32_t to) const
            {
                Vec3 direction = nodes_[to].position - nodes_[from].position;
                direction.z = 0.0f;
                return direction * (1.0f / (Length(direction) + 1e-6f));
            }

            // Which way a road goes on at each node, also through junctions: the straightest pairs belong together.
            void FindContinuations()
            {
                constexpr float kLargestBend = 42.0f; // degrees
                constexpr float kOtherRoad = 12.0f;   // for a different number of lanes
                next_.resize(nodes_.size());
                for (std::uint32_t node = 0; node < nodes_.size(); ++node)
                {
                    const std::vector<Neighbor>& around = neighbors_[node];
                    std::vector<std::uint32_t>& next = next_[node];
                    next.assign(around.size(), kNobody);
                    if (around.size() == 2)
                    {
                        next = {around[1].node, around[0].node};
                        continue;
                    }
                    struct Pair
                    {
                        float score;
                        float bend;
                        std::size_t a;
                        std::size_t b;
                    };
                    std::vector<Pair> pairs;
                    for (std::size_t a = 0; a < around.size(); ++a)
                    {
                        for (std::size_t b = 0; b < a; ++b)
                        {
                            const float cosine = -Dot(Towards(node, around[a].node), Towards(node, around[b].node));
                            const float bend = std::acos(std::clamp(cosine, -1.0f, 1.0f)) * 180.0f / std::numbers::pi_v<float>;
                            const files::RoadLink& first = links_[around[a].link];
                            const files::RoadLink& second = links_[around[b].link];
                            const bool isSame = first.lanes == second.lanes && first.twoWay == second.twoWay;
                            pairs.push_back({bend + (isSame ? 0.0f : kOtherRoad), bend, a, b});
                        }
                    }
                    std::ranges::stable_sort(pairs, {}, &Pair::score);
                    for (const Pair& pair : pairs)
                    {
                        if (pair.bend < kLargestBend && next[pair.a] == kNobody && next[pair.b] == kNobody)
                        {
                            next[pair.a] = around[pair.b].node;
                            next[pair.b] = around[pair.a].node;
                        }
                    }
                }
            }

            std::vector<std::uint32_t> Follow(std::uint32_t from, std::uint32_t to, std::vector<bool>& used) const
            {
                std::vector<std::uint32_t> way{from, to};
                while (true)
                {
                    const std::vector<Neighbor>& around = neighbors_[to];
                    const auto cameFrom = std::ranges::find(around, from, &Neighbor::node) - around.begin();
                    const std::uint32_t next = next_[to][cameFrom];
                    if (next == kNobody)
                    {
                        return way;
                    }
                    const std::uint32_t link = std::ranges::find(around, next, &Neighbor::node)->link;
                    if (used[link])
                    {
                        return way;
                    }
                    used[link] = true;
                    way.push_back(next);
                    from = to;
                    to = next;
                }
            }

            void DrawStroke(const std::vector<std::uint32_t>& stroke, std::vector<Draft>& drafts) const
            {
                const std::size_t count = stroke.size() - 1;
                std::vector<const files::RoadLink*> links(count);
                std::vector<float> lengths(count);
                std::vector<std::uint8_t> isHighway(count);
                for (std::size_t i = 0; i < count; ++i)
                {
                    links[i] = &LinkBetween(stroke[i], stroke[i + 1]);
                    lengths[i] = FlatDistance(nodes_[stroke[i]].position, nodes_[stroke[i + 1]].position);
                    isHighway[i] = nodes_[stroke[i]].highway && nodes_[stroke[i + 1]].highway;
                }
                FindHighways(stroke, links, lengths, isHighway);

                const auto runs = isHighway;
                ForEachRun(runs, [&](std::size_t first, std::size_t end)
                {
                    std::vector<Vec3> nodes;
                    std::vector<int> lanes;
                    std::size_t twoWay = 0;
                    for (std::size_t i = first; i <= end; ++i)
                    {
                        nodes.push_back(nodes_[stroke[i]].position);
                        if (i < end)
                        {
                            lanes.push_back(links[i]->lanes);
                            twoWay += links[i]->twoWay ? 1 : 0;
                        }
                    }
                    std::vector<Vec3> points = Smooth(nodes);
                    if (points.size() < 2)
                    {
                        return;
                    }
                    Relax(points, 6);
                    Draft draft;
                    RoadLine& line = draft.line;
                    line.kind = isHighway[first] != 0 ? RoadKind::Highway : RoadKind::Road;
                    line.points = std::move(points);
                    std::ranges::sort(lanes);
                    line.lanes = (lanes[(lanes.size() - 1) / 2] + lanes[lanes.size() / 2]) / 2;
                    line.isTwoWay = 2 * twoWay >= end - first;
                    line.isDead = {neighbors_[stroke[first]].size() == 1, neighbors_[stroke[end]].size() == 1};
                    if (line.kind == RoadKind::Road && IsQuiet(std::span(stroke).subspan(first, end - first + 1), line))
                    {
                        line.kind = RoadKind::Highway;
                    }
                    const bool isWide = line.lanes >= 2;
                    line.width = line.kind == RoadKind::Highway ? (isWide ? 12.6f : 8.0f) : (isWide ? 11.6f : 7.4f);
                    drafts.push_back(std::move(draft));
                });
            }

            // A highway neither stops for a few hundred meters nor lasts only that long.
            void FindHighways(const std::vector<std::uint32_t>& stroke, const std::vector<const files::RoadLink*>& links,
                              const std::vector<float>& lengths, std::vector<std::uint8_t>& isHighway) const
            {
                constexpr float kShortStop = 700.0f;
                constexpr float kShortHighway = 500.0f;
                constexpr float kLongestStart = 650.0f;
                for (const std::uint8_t wanted : {0, 1})
                {
                    const std::vector<std::uint8_t> before = isHighway;
                    ForEachRun(before, [&](std::size_t first, std::size_t end)
                    {
                        if (isHighway[first] != wanted)
                        {
                            return;
                        }
                        const bool isInside = first > 0 && end < before.size();
                        const bool isOneWay = std::all_of(
                            links.begin() + static_cast<std::ptrdiff_t>(first), links.begin() + static_cast<std::ptrdiff_t>(end),
                            [](const files::RoadLink* link) { return !link->twoWay && link->lanes >= 2; });
                        const float length = Sum(lengths, first, end);
                        const bool isShort = length < (wanted != 0 ? kShortHighway : kShortStop) || (wanted == 0 && isOneWay);
                        if (isShort && (wanted != 0 || isInside))
                        {
                            std::fill(isHighway.begin() + static_cast<std::ptrdiff_t>(first),
                                      isHighway.begin() + static_cast<std::ptrdiff_t>(end),
                                      static_cast<std::uint8_t>(1 - wanted));
                        }
                    });
                }
                // A highway begins at the last junction before it.
                const std::vector<std::uint8_t> before = isHighway;
                ForEachRun(before, [&](std::size_t first, std::size_t end)
                {
                    if (before[first] == 0)
                    {
                        return;
                    }
                    float length = 0.0f;
                    for (std::size_t i = first; i > 0 && isHighway[i - 1] == 0 && length < kLongestStart; --i)
                    {
                        if (neighbors_[stroke[i]].size() > 2)
                        {
                            break;
                        }
                        isHighway[i - 1] = 1;
                        length += lengths[i - 1];
                    }
                    length = 0.0f;
                    for (std::size_t i = end; i < isHighway.size() && isHighway[i] == 0 && length < kLongestStart; ++i)
                    {
                        if (neighbors_[stroke[i]].size() > 2)
                        {
                            break;
                        }
                        isHighway[i] = 1;
                        length += lengths[i];
                    }
                });
            }

            // A long one-way road with several lanes and almost no real crossings is a highway, whatever the game calls it.
            bool IsQuiet(std::span<const std::uint32_t> stroke, const RoadLine& line) const
            {
                constexpr float kShortest = 700.0f;
                constexpr float kMostCrossings = 3.5f; // per kilometer
                const float length = LengthOf(line.points);
                if (line.isTwoWay || line.lanes < 2 || length < kShortest ||
                    FlatDistance(line.points.front(), line.points.back()) < 0.25f * length)
                {
                    return false;
                }
                int crossings = 0;
                for (std::size_t i = 1; i + 1 < stroke.size(); ++i)
                {
                    const Vec3 along = Towards(stroke[i - 1], stroke[i + 1]);
                    for (const Neighbor& neighbor : neighbors_[stroke[i]])
                    {
                        if (neighbor.node != stroke[i - 1] && neighbor.node != stroke[i + 1])
                        {
                            crossings += std::fabs(Dot(Towards(stroke[i], neighbor.node), along)) < 0.72f ? 1 : 0;
                        }
                    }
                }
                return static_cast<float>(crossings) / (length / 1000.0f) < kMostCrossings;
            }

            static constexpr std::uint32_t kNobody = std::numeric_limits<std::uint32_t>::max();

            const std::vector<files::RoadNode>& nodes_;
            const std::vector<files::RoadLink>& links_;
            std::vector<std::vector<Neighbor>> neighbors_;
            // For each neighbor of a node: the node where a road from there goes on.
            std::vector<std::vector<std::uint32_t>> next_;
        };

        // Puts the lines onto the ground of the game and measures the roads there.
        class LineFitter
        {
        public:
            LineFitter(const World& world, const Ground& ground, const Parts& parts, const std::vector<std::uint8_t>& visible,
                       const SurfaceFinder& surfaces, const Workers& workers)
                : world_(world), ground_(ground), parts_(parts), workers_(workers), surfaces_(surfaces),
                  tops_(world, [&](std::uint32_t face)
                        { return visible[face] != 0 && parts.kinds[face] != Kind::Water && parts.kinds[face] != Kind::Bars; })
            {
            }

            std::vector<RoadLine> Fit(std::vector<Draft> drafts)
            {
                workers_.ForEach(drafts.size(), [&](std::size_t i) { MeasureTarmac(drafts[i]); });
                JoinDeadEnds(drafts);
                AddMissingRoads(drafts);

                std::vector<std::vector<RoadLine>> results(drafts.size());
                workers_.ForEach(drafts.size(), [&](std::size_t i)
                {
                    std::vector<std::uint8_t> isRoad;
                    if (FollowGround(drafts[i], isRoad))
                    {
                        results[i] = Split(drafts[i].line, isRoad);
                    }
                });
                std::vector<RoadLine> lines;
                for (std::vector<RoadLine>& result : results)
                {
                    std::ranges::move(result, std::back_inserter(lines));
                }
                LeaveOutLonelyRoads(lines);
                return lines;
            }

        private:
            static constexpr int kFarthest = 26; // meters from the line that are searched for the edge of a road

            bool IsTarmac(std::uint32_t face) const
            {
                return world_.TextureAt(face).surface == Surface::Tarmac;
            }

            // The tarmac whose height is the nearest to `z`.
            SurfaceFinder::Hit NearestTarmac(float x, float y, float z, float reach) const
            {
                return surfaces_.Nearest(x, y, z, reach, [this](std::uint32_t face) { return IsTarmac(face); });
            }

            void MeasureTarmac(Draft& draft) const
            {
                const std::vector<Vec3>& points = draft.line.points;
                draft.tarmac.assign(points.size(), kUnknown);
                draft.reach = {draft.tarmac, draft.tarmac};
                if (draft.line.kind == RoadKind::Rail)
                {
                    return;
                }
                std::size_t known = 0;
                for (std::size_t i = 0; i < points.size(); ++i)
                {
                    constexpr float kReach = 5.4f;
                    if (const auto hit = NearestTarmac(points[i].x, points[i].y, points[i].z, kReach))
                    {
                        draft.tarmac[i] = hit.z;
                    }
                }
                TraceTarmac(points, draft.tarmac);
                known = static_cast<std::size_t>(std::ranges::count_if(draft.tarmac, [](float z) { return !std::isnan(z); }));
                if (known < 2)
                {
                    return;
                }

                std::vector<float> heights = draft.tarmac;
                FillBetween(heights);
                const std::vector<Vec3> directions = DirectionsOf(points);
                for (const int side : {0, 1})
                {
                    const float sign = side == 0 ? 1.0f : -1.0f;
                    for (std::size_t i = 0; i < points.size(); ++i)
                    {
                        // The road ends where the tarmac is missing for two meters.
                        int missing = 0;
                        int reach = kFarthest;
                        for (int step = 1; step <= kFarthest; ++step)
                        {
                            const float offset = static_cast<float>(step) * sign;
                            const float x = points[i].x - directions[i].y * offset;
                            const float y = points[i].y + directions[i].x * offset;
                            missing = NearestTarmac(x, y, heights[i], 0.8f + 0.05f * static_cast<float>(step)) ? 0 : missing + 1;
                            if (missing == 2 || (missing == 1 && step == kFarthest))
                            {
                                reach = step - missing;
                                break;
                            }
                        }
                        const float edge = static_cast<float>(reach) + 0.3f;
                        draft.reach[side][i] = edge < 2.0f ? kUnknown : edge;
                    }
                }
            }

            // Follows the tarmac from where its height is known: the nodes of the game can lie many meters below the top
            // of a hill.
            void TraceTarmac(const std::vector<Vec3>& points, std::vector<float>& heights) const
            {
                constexpr float kReach = 1.6f;
                const auto follow = [&](std::size_t i, std::size_t from)
                {
                    if (std::isnan(heights[i]) && !std::isnan(heights[from]))
                    {
                        if (const auto hit = NearestTarmac(points[i].x, points[i].y, heights[from], kReach))
                        {
                            heights[i] = hit.z;
                        }
                    }
                };
                for (std::size_t i = 1; i < heights.size(); ++i)
                {
                    follow(i, i - 1);
                }
                for (std::size_t i = heights.size() - 1; i-- > 0;)
                {
                    follow(i, i + 1);
                }
            }

            // Dead ends that face each other over tarmac belong together.
            void JoinDeadEnds(std::vector<Draft>& drafts) const
            {
                struct End
                {
                    std::size_t draft;
                    int side; // 0 for the start of the line, 1 for its end
                    Vec3 at;
                    Vec3 direction; // out of the road
                };
                std::vector<End> ends;
                for (std::size_t i = 0; i < drafts.size(); ++i)
                {
                    const RoadLine& line = drafts[i].line;
                    for (const int side : {0, 1})
                    {
                        if (line.kind != RoadKind::Rail && line.isDead[side])
                        {
                            const std::size_t inner = std::min<std::size_t>(4, line.Size() - 1);
                            const Vec3& last = side == 0 ? line.points.front() : line.points.back();
                            const Vec3& before = side == 0 ? line.points[inner] : line.points[line.Size() - 1 - inner];
                            Vec3 direction = last - before;
                            direction.z = 0.0f;
                            ends.push_back({i, side, last, direction * (1.0f / (Length(direction) + 1e-9f))});
                        }
                    }
                }
                std::vector<bool> isDone(ends.size());
                for (std::size_t i = 0; i < ends.size(); ++i)
                {
                    const End& end = ends[i];
                    std::optional<std::size_t> best;
                    float shortest = 170.0f;
                    std::vector<Vec3> between;
                    for (std::size_t j = 0; j < ends.size() && !isDone[i]; ++j)
                    {
                        const End& other = ends[j];
                        Vec3 way = other.at - end.at;
                        way.z = 0.0f;
                        const float length = Length(way);
                        if (j == i || isDone[j] || length <= 8.0f || length >= shortest ||
                            Dot(way, end.direction) < 0.72f * length || -Dot(way, other.direction) < 0.72f * length ||
                            std::fabs(other.at.z - end.at.z) > 12.0f)
                        {
                            continue;
                        }
                        const int count = static_cast<int>(length / kStep) + 1;
                        std::vector<Vec3> points;
                        int onTarmac = 0;
                        for (int step = 0; step < count; ++step)
                        {
                            const float share = static_cast<float>(step) / static_cast<float>(std::max(1, count - 1));
                            points.push_back(end.at + (other.at - end.at) * share);
                            onTarmac += NearestTarmac(points.back().x, points.back().y, points.back().z, 3.5f) ? 1 : 0;
                        }
                        if (static_cast<float>(onTarmac) > 0.7f * static_cast<float>(count))
                        {
                            best = j;
                            shortest = length;
                            between = std::move(points);
                        }
                    }
                    if (!best)
                    {
                        continue;
                    }
                    isDone[i] = isDone[*best] = true;
                    const RoadLine& a = drafts[end.draft].line;
                    const RoadLine& b = drafts[ends[*best].draft].line;
                    RoadLine line;
                    line.points = std::move(between);
                    line.width = std::max(a.width, b.width);
                    line.kind = b.kind == RoadKind::Highway ? RoadKind::Highway : a.kind;
                    line.lanes = a.lanes;
                    line.isTwoWay = a.isTwoWay;
                    AddRoad(std::move(line), 3.5f, drafts);
                    drafts[end.draft].line.isDead[end.side] = false;
                    drafts[ends[*best].draft].line.isDead[ends[*best].side] = false;
                }
            }

            void AddRoad(RoadLine line, float reach, std::vector<Draft>& drafts) const
            {
                Draft draft;
                draft.tarmac.assign(line.Size(), kUnknown);
                draft.reach = {draft.tarmac, draft.tarmac};
                for (std::size_t i = 0; i < line.Size(); ++i)
                {
                    if (const auto hit = NearestTarmac(line.points[i].x, line.points[i].y, line.points[i].z, reach))
                    {
                        draft.tarmac[i] = hit.z;
                    }
                }
                draft.line = std::move(line);
                drafts.push_back(std::move(draft));
            }

            void AddMissingRoads(std::vector<Draft>& drafts) const
            {
                RoadLine gap;
                gap.kind = RoadKind::Highway;
                gap.width = 12.6f;
                gap.lanes = 2;
                constexpr int kPoints = 31;
                for (int i = 0; i < kPoints; ++i)
                {
                    gap.points.push_back(kGap[0] + (kGap[1] - kGap[0]) * (static_cast<float>(i) / (kPoints - 1)));
                }
                AddRoad(std::move(gap), 4.0f, drafts);

                for (const ExtraRoad& road : ExtraRoads())
                {
                    RoadLine line;
                    line.width = road.width;
                    line.points = Smooth(road.points);
                    std::vector<float> heights;
                    for (const Vec3& point : line.points)
                    {
                        heights.push_back(ground_.HeightAt(point));
                    }
                    heights = Median(heights, 15);
                    for (std::size_t i = 0; i < line.Size(); ++i)
                    {
                        line.points[i].z = heights[i];
                    }
                    AddRoad(std::move(line), 4.0f, drafts);
                }
            }

            // Gives a line its heights, widths and tunnels. False if it is no road at all. `isRoad` tells it for each point.
            bool FollowGround(Draft& draft, std::vector<std::uint8_t>& isRoad) const
            {
                RoadLine& line = draft.line;
                const std::size_t count = line.Size();
                const std::vector<float> steps = StepsOf(line.points);
                line.length = Sum(steps, 0, count);

                // The surface under each point. A line that hangs in the air is no road.
                std::vector<float> heights(count, kUnknown);
                std::vector<std::uint32_t> faces(count, SurfaceFinder::kNone);
                std::size_t found = 0;
                for (std::size_t i = 0; i < count; ++i)
                {
                    constexpr float kReach = 2.6f;
                    const Vec3& point = line.points[i];
                    if (const auto hit = surfaces_.Nearest(point.x, point.y, point.z, kReach))
                    {
                        heights[i] = hit.z;
                        faces[i] = hit.face;
                        ++found;
                    }
                }
                if (static_cast<float>(found) < 0.35f * static_cast<float>(count))
                {
                    return false;
                }
                std::size_t natural = 0;
                std::size_t crop = 0;
                for (const std::uint32_t face : faces)
                {
                    if (face != SurfaceFinder::kNone)
                    {
                        natural += IsNatural(world_.TextureAt(face).surface) ? 1 : 0;
                        crop += world_.TextureAt(face).surface == Surface::Crop ? 1 : 0;
                    }
                }

                // The road that the player sees wins over what lies under it.
                std::vector<std::uint8_t> isBetter(count);
                for (std::size_t i = 0; i < count; ++i)
                {
                    const bool isKnown = faces[i] != SurfaceFinder::kNone;
                    isBetter[i] = !std::isnan(draft.tarmac[i]) &&
                                  (!isKnown || (IsNatural(world_.TextureAt(faces[i]).surface) && draft.tarmac[i] > heights[i]));
                }
                ForEachRun(isBetter, [&](std::size_t first, std::size_t end)
                {
                    if (isBetter[first] != 0 && Sum(steps, first, end) > 9.0f)
                    {
                        std::copy(draft.tarmac.begin() + static_cast<std::ptrdiff_t>(first),
                                  draft.tarmac.begin() + static_cast<std::ptrdiff_t>(end),
                                  heights.begin() + static_cast<std::ptrdiff_t>(first));
                    }
                });
                std::vector<std::uint8_t> isMissing(count);
                std::ranges::transform(heights, isMissing.begin(), [](float z) { return std::isnan(z) ? 1 : 0; });
                FillBetween(heights);
                for (std::size_t i = 0; i < count; ++i)
                {
                    if (isMissing[i] != 0 && std::fabs(heights[i] - line.points[i].z) > 2.6f)
                    {
                        heights[i] = line.points[i].z;
                    }
                }
                heights = Median(heights, 5);
                for (std::size_t i = 0; i < count; ++i)
                {
                    line.points[i].z = heights[i];
                }

                const float share = 1.0f / static_cast<float>(found);
                if (line.kind == RoadKind::Road && static_cast<float>(natural) * share > 0.55f)
                {
                    line.kind = RoadKind::Dirt;
                    line.width = 5.0f;
                    // The rounds of a tractor in its fields are no roads.
                    const float onCrop = static_cast<float>(crop) * share;
                    if (onCrop > 0.45f || (onCrop > 0.2f && FlatDistance(line.points.front(), line.points.back()) < 20.0f))
                    {
                        return false;
                    }
                }
                line.left = WidthsOf(line, draft.reach[0]);
                line.right = WidthsOf(line, draft.reach[1]);
                FindTunnels(line, steps);
                FindGaps(draft, steps, isMissing, isRoad);
                return true;
            }

            // The real width of one side of a road, without the bays, crossings and yards along the way.
            std::vector<float> WidthsOf(const RoadLine& line, const std::vector<float>& reach) const
            {
                const float usual = line.width / 2.0f;
                std::vector<float> widths(line.Size(), usual);
                if (line.kind != RoadKind::Road && line.kind != RoadKind::Highway)
                {
                    return widths;
                }
                constexpr int kWindow = 13; // points on each side
                const int count = static_cast<int>(line.Size());
                std::vector<float> sorted;
                for (int i = 0; i < count; ++i)
                {
                    sorted.clear();
                    for (int j = i - kWindow; j <= i + kWindow; ++j)
                    {
                        const float value = reach[std::clamp(j, 0, count - 1)];
                        if (!std::isnan(value))
                        {
                            sorted.push_back(value);
                        }
                    }
                    if (static_cast<float>(sorted.size()) <= 0.4f * (2 * kWindow + 1))
                    {
                        continue;
                    }
                    std::ranges::sort(sorted);
                    const float place = 0.38f * static_cast<float>(sorted.size() - 1);
                    const auto below = static_cast<std::size_t>(place);
                    const float value = std::lerp(sorted[below], sorted[std::min(below + 1, sorted.size() - 1)],
                                                  place - static_cast<float>(below));
                    widths[i] = line.kind == RoadKind::Highway
                                    ? std::clamp(value, usual * 0.85f, 15.0f)
                                    : std::clamp(usual + (value - usual) * 0.7f, usual * 0.8f, usual * 1.28f);
                }
                return Average(widths, 11);
            }

            void FindTunnels(RoadLine& line, const std::vector<float>& steps) const
            {
                constexpr float kAbove = 3.2f;
                constexpr float kShortDaylight = 16.0f;
                constexpr float kShortest = 45.0f; // a shorter one is only a building or a bridge above the road
                const std::size_t count = line.Size();
                std::vector<std::uint8_t> isCovered(count);
                std::vector<std::uint8_t> isUnderHill(count);
                for (std::size_t i = 0; i < count; ++i)
                {
                    // The middle of the square meter that the point lies in.
                    const Vec3& point = line.points[i];
                    const auto hit = tops_.Top(std::floor(point.x) + 0.5f, std::floor(point.y) + 0.5f);
                    if (hit && hit.z > point.z + kAbove)
                    {
                        isCovered[i] = 1;
                        const Kind kind = parts_.kinds[hit.face];
                        const bool isHill = (kind == Kind::Ground && (ground_.faces[hit.face] & Ground::kDeck) == 0) ||
                                            kind == Kind::Rock;
                        const bool isWork = line.kind == RoadKind::Highway && (kind == Kind::House || kind == Kind::Concrete);
                        isUnderHill[i] = isHill || isWork;
                    }
                }
                const std::vector<std::uint8_t> before = isCovered;
                ForEachRun(before, [&](std::size_t first, std::size_t end)
                {
                    if (before[first] == 0 && first > 0 && end < count && Sum(steps, first, end) < kShortDaylight)
                    {
                        std::fill(isCovered.begin() + static_cast<std::ptrdiff_t>(first),
                                  isCovered.begin() + static_cast<std::ptrdiff_t>(end), std::uint8_t{1});
                    }
                });
                line.isTunnel.assign(count, 0);
                ForEachRun(isCovered, [&](std::size_t first, std::size_t end)
                {
                    const auto hill = std::accumulate(isUnderHill.begin() + static_cast<std::ptrdiff_t>(first),
                                                      isUnderHill.begin() + static_cast<std::ptrdiff_t>(end), std::size_t{0});
                    if (isCovered[first] != 0 && Sum(steps, first, end) > kShortest && 2 * hill > end - first)
                    {
                        std::fill(line.isTunnel.begin() + static_cast<std::ptrdiff_t>(first),
                                  line.isTunnel.begin() + static_cast<std::ptrdiff_t>(end), std::uint8_t{1});
                    }
                });
            }

            // Long parts without a surface are no road, and neither are lines across aprons and yards.
            void FindGaps(const Draft& draft, const std::vector<float>& steps, const std::vector<std::uint8_t>& isMissing,
                          std::vector<std::uint8_t>& isRoad) const
            {
                const RoadLine& line = draft.line;
                const std::size_t count = line.Size();
                isRoad.assign(count, 1);
                const auto leaveOut = [&](std::size_t first, std::size_t end)
                {
                    std::fill(isRoad.begin() + static_cast<std::ptrdiff_t>(first),
                              isRoad.begin() + static_cast<std::ptrdiff_t>(end), std::uint8_t{0});
                };
                ForEachRun(isMissing, [&](std::size_t first, std::size_t end)
                {
                    if (isMissing[first] != 0 && Sum(steps, first, end) > 25.0f)
                    {
                        leaveOut(first, end);
                    }
                });
                if (line.kind != RoadKind::Road)
                {
                    return;
                }
                const float limit = line.isDead[0] || line.isDead[1] ? 11.0f : 15.0f;
                std::vector<float> isWide(count);
                for (std::size_t i = 0; i < count; ++i)
                {
                    // An unknown reach is not larger than anything.
                    isWide[i] = draft.reach[0][i] > limit && draft.reach[1][i] > limit ? 1.0f : 0.0f;
                }
                isWide = Average(isWide, 13);
                std::vector<std::uint8_t> isYard(count);
                std::ranges::transform(isWide, isYard.begin(), [](float share) { return share > 0.6f ? 1 : 0; });
                ForEachRun(isYard, [&](std::size_t first, std::size_t end)
                {
                    const bool isAtDeadEnd = (line.isDead[0] && first == 0) || (line.isDead[1] && end == count);
                    if (isYard[first] != 0 && Sum(steps, first, end) > (isAtDeadEnd ? 42.0f : 260.0f))
                    {
                        leaveOut(first, end);
                    }
                });
            }

            // The parts of a line that are road. Short dead ends are driveways and disappear.
            static std::vector<RoadLine> Split(const RoadLine& line, const std::vector<std::uint8_t>& isRoad)
            {
                std::vector<RoadLine> result;
                ForEachRun(isRoad, [&](std::size_t first, std::size_t end)
                {
                    if (isRoad[first] == 0)
                    {
                        return;
                    }
                    const auto part = [&](const auto& values)
                    {
                        return std::remove_cvref_t<decltype(values)>(values.begin() + static_cast<std::ptrdiff_t>(first),
                                                                     values.begin() + static_cast<std::ptrdiff_t>(end));
                    };
                    const std::array<bool, 2> isCut{first > 0, end < line.Size()};
                    RoadLine piece = line;
                    piece.points = part(line.points);
                    piece.left = part(line.left);
                    piece.right = part(line.right);
                    piece.isTunnel = part(line.isTunnel);
                    piece.length = LengthOf(piece.points);
                    if (line.kind != RoadKind::Rail)
                    {
                        piece.isCut = isCut;
                        piece.isDead = {line.isDead[0] || isCut[0], line.isDead[1] || isCut[1]};
                    }
                    const bool isSmall = line.kind == RoadKind::Road || line.kind == RoadKind::Dirt;
                    const bool isDriveway = isSmall && (piece.isDead[0] || piece.isDead[1]) && piece.length < 38.0f;
                    const bool isRest = (isCut[0] || isCut[1]) && piece.length < 60.0f;
                    if (piece.Size() >= 3 && !isDriveway && !isRest)
                    {
                        result.push_back(std::move(piece));
                    }
                });
                return result;
            }

            // Bits of road that belong to nothing: car parks, yards, runways.
            static void LeaveOutLonelyRoads(std::vector<RoadLine>& lines)
            {
                constexpr float kTouch = 7.0f;
                constexpr float kLonely = 260.0f; // meters of road that are connected
                std::vector<Vec3> points;
                std::vector<std::uint32_t> lineOf;
                for (std::uint32_t i = 0; i < lines.size(); ++i)
                {
                    if (lines[i].kind != RoadKind::Rail)
                    {
                        points.insert(points.end(), lines[i].points.begin(), lines[i].points.end());
                        lineOf.resize(points.size(), i);
                    }
                }
                const bake::PointIndex index(std::move(points));
                bake::Sets sets(lines.size());
                for (std::uint32_t i = 0; i < lines.size(); ++i)
                {
                    if (lines[i].kind == RoadKind::Rail)
                    {
                        continue;
                    }
                    for (const Vec3& end : {lines[i].points.front(), lines[i].points.back()})
                    {
                        index.ForEachWithin(end, kTouch, [&](std::uint32_t point, float distance)
                        {
                            if (std::hypot(distance, index.Points()[point].z - end.z) <= kTouch)
                            {
                                sets.Join(i, lineOf[point]);
                            }
                        });
                    }
                }
                std::vector<float> lengths(lines.size());
                for (std::uint32_t i = 0; i < lines.size(); ++i)
                {
                    lengths[sets.Find(i)] += lines[i].length;
                }
                std::vector<RoadLine> kept;
                for (std::uint32_t i = 0; i < lines.size(); ++i)
                {
                    if (lines[i].kind == RoadKind::Rail || lengths[sets.Find(i)] >= kLonely)
                    {
                        kept.push_back(std::move(lines[i]));
                    }
                }
                lines = std::move(kept);
            }

            const World& world_;
            const Ground& ground_;
            const Parts& parts_;
            const Workers& workers_;
            const SurfaceFinder& surfaces_;
            SurfaceFinder tops_;     // everything that one sees from above
        };
    }

    SurfaceFinder MakeGroundFinder(const World& world, const Parts& parts)
    {
        return SurfaceFinder(world, [&](std::uint32_t face)
        {
            const Vec3 across = world.At(face).Across();
            return parts.kinds[face] == Kind::Ground && across.z > 0.35f * Length(across);
        });
    }

    std::vector<Vec3> DirectionsOf(const std::vector<Vec3>& points)
    {
        std::vector<Vec3> directions(points.size());
        for (std::size_t i = 0; i < points.size(); ++i)
        {
            const Vec3& before = points[i == 0 ? 0 : i - 1];
            const Vec3& after = points[std::min(i + 1, points.size() - 1)];
            Vec3 direction = after - before;
            direction.z = 0.0f;
            directions[i] = direction * (1.0f / (Length(direction) + 1e-9f));
        }
        return directions;
    }

    std::vector<float> DistancesAlong(const std::vector<Vec3>& points)
    {
        std::vector<float> distances(points.size());
        for (std::size_t i = 1; i < points.size(); ++i)
        {
            distances[i] = distances[i - 1] + FlatDistance(points[i], points[i - 1]);
        }
        return distances;
    }

    RoadLines FindRoadLines(const World& world, const Ground& ground, const Parts& parts,
                            const std::vector<std::uint8_t>& visible, const SurfaceFinder& surfaces,
                            const files::RoadNetwork& network, const std::vector<std::vector<Vec3>>& tracks,
                            const Workers& workers)
    {
        LineDrawer drawer(network);
        std::vector<Draft> drafts = drawer.Draw();
        // The railway around the state and the tram of San Fierro. The other files of the game are the same tracks again.
        constexpr std::size_t kUsedTracks[] = {0, 3};
        for (const std::size_t number : kUsedTracks)
        {
            if (number >= tracks.size())
            {
                continue;
            }
            constexpr float kJump = 120.0f; // a longer step leads to another piece of track
            const std::vector<Vec3>& track = tracks[number];
            for (std::size_t first = 0; first < track.size();)
            {
                std::size_t end = first + 1;
                while (end < track.size() && FlatDistance(track[end], track[end - 1]) <= kJump)
                {
                    ++end;
                }
                Draft draft;
                draft.line.kind = RoadKind::Rail;
                draft.line.width = 4.4f;
                draft.line.points = Smooth(std::span(track).subspan(first, end - first));
                if (end - first > 3 && draft.line.Size() > 1)
                {
                    drafts.push_back(std::move(draft));
                }
                first = end;
            }
        }
        RoadLines result;
        result.junctions = drawer.Junctions();
        result.lines = LineFitter(world, ground, parts, visible, surfaces, workers).Fit(std::move(drafts));
        return result;
    }
}
