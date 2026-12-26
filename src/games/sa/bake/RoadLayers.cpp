#include "games/sa/bake/RoadLayers.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>
#include <utility>
#include <vector>

#include "core/bake/PointIndex.h"
#include "games/sa/bake/Land.h"
#include "games/sa/bake/Palette.h"

namespace parallax::sa::baker
{
    namespace
    {
        using bake::ColoredShape;
        using bake::PointIndex;

        // Marks lie a little above their road, in meters.
        constexpr float kLift = 0.34f;

        Vec3 MiddleOf(const Shape& shape)
        {
            return (shape[0] + shape[1] + shape[2]) * (1.0f / 3.0f);
        }

        // Knows where the land hides a road.
        class LandAbove
        {
        public:
            explicit LandAbove(const HeightMap& surface) : surface_(surface)
            {
            }

            // Roads in tunnels and under plazas are not to be seen, not even through the ground.
            bool Hides(const Shape& shape) const
            {
                constexpr float kAbove = 2.2f;
                const Vec3 middle = MiddleOf(shape);
                const int x = PixelOf(middle.x, LandHeights::kCell);
                const int y = PixelOf(middle.y, LandHeights::kCell);
                return HeightAt(x, y) >= middle.z + kAbove;
            }

            // A road does not dive under the bank beside it: where the ground is a little higher on all sides, the road
            // goes up to it.
            Shape Lifted(Shape shape) const
            {
                constexpr float kReach = 2.4f;
                constexpr float kOnGround = 0.03f;
                for (Vec3& corner : shape)
                {
                    const int x = PixelOf(corner.x, LandHeights::kCell);
                    const int y = PixelOf(corner.y, LandHeights::kCell);
                    float lowest = 1e9f;
                    for (int ny = y - 1; ny <= y + 1; ++ny)
                    {
                        for (int nx = x - 1; nx <= x + 1; ++nx)
                        {
                            lowest = std::min(lowest, HeightAt(nx, ny));
                        }
                    }
                    if (lowest > corner.z && lowest < corner.z + kReach)
                    {
                        corner.z = lowest + kOnGround;
                    }
                }
                return shape;
            }

        private:
            float HeightAt(int x, int y) const
            {
                return surface_.Near(x, y) * kHeightStep; // very low where there is no land
            }

            const HeightMap& surface_;
        };

        // Collects the triangles of one layer.
        class Layer
        {
        public:
            Layer(map::Layer layer, const Color& color, std::uint32_t opacity = 255)
                : layer_(layer), color_(PackColor(color, opacity))
            {
            }

            void Add(const Shape& shape)
            {
                shapes_.push_back({shape, {color_, color_, color_}});
            }

            void Add(const Shape& shape, const std::array<std::uint32_t, 3>& colors)
            {
                shapes_.push_back({shape, colors});
            }

            void AddVisible(std::span<const Shape> shapes, const LandAbove& land)
            {
                for (const Shape& shape : shapes)
                {
                    if (!land.Hides(shape))
                    {
                        Add(land.Lifted(shape));
                    }
                }
            }

            void PutInto(bake::SceneBuilder& scene, map::Detail detail) const
            {
                scene.Add(detail, layer_, shapes_);
            }

        private:
            map::Layer layer_;
            std::uint32_t color_;
            std::vector<ColoredShape> shapes_;
        };

        // A part of a road that can be asked for the place at any distance from its start.
        class Course
        {
        public:
            explicit Course(std::vector<Vec3> points) : points_(std::move(points)), distances_(DistancesAlong(points_))
            {
            }

            float Length() const
            {
                return distances_.back();
            }

            Vec3 At(float distance) const
            {
                const auto next = std::ranges::upper_bound(distances_, distance);
                if (next == distances_.begin())
                {
                    return points_.front();
                }
                if (next == distances_.end())
                {
                    return points_.back();
                }
                const auto i = static_cast<std::size_t>(next - distances_.begin());
                const float share = (distance - distances_[i - 1]) / (distances_[i] - distances_[i - 1]);
                return points_[i - 1] + (points_[i] - points_[i - 1]) * share;
            }

        private:
            std::vector<Vec3> points_;
            std::vector<float> distances_;
        };

        // To the left of a line from one place to another, with this length.
        Vec3 Across(const Vec3& from, const Vec3& to, float length)
        {
            const float factor = length / (FlatDistance(from, to) + 1e-9f);
            return {(from.y - to.y) * factor, (to.x - from.x) * factor, 0.0f};
        }

        // Marks consist of flat strips. Both triangles of a strip stay together.
        struct Strip
        {
            std::array<Vec3, 4> corners; // around it
            Vec3 middle;                 // on the road

            std::array<Shape, 2> Shapes() const
            {
                return {Shape{corners[0], corners[1], corners[2]}, Shape{corners[0], corners[2], corners[3]}};
            }
        };

        Strip MakeStrip(const Vec3& from, const Vec3& to, const Vec3& atStart, const Vec3& atEnd)
        {
            const Vec3 up{0.0f, 0.0f, kLift};
            return {{from - atStart + up, to - atEnd + up, to + atEnd + up, from + atStart + up}, (from + to) * 0.5f};
        }

        std::vector<Strip> MakeDashes(const Course& course, float length, float gap, float width)
        {
            std::vector<Strip> result;
            for (int i = 0;; ++i)
            {
                const float start = gap / 2.0f + static_cast<float>(i) * (length + gap);
                if (start >= course.Length() - length)
                {
                    return result;
                }
                const Vec3 from = course.At(start);
                const Vec3 to = course.At(start + length);
                const Vec3 across = Across(from, to, width / 2.0f);
                result.push_back(MakeStrip(from, to, across, across));
                result.back().middle = course.At(start + length / 2.0f);
            }
        }

        // The points of a line that are enough to draw it.
        std::vector<std::size_t> Thinned(const std::vector<Vec3>& points)
        {
            constexpr float kError = 0.09f; // meters
            constexpr float kLongest = 40.0f;
            std::vector<std::size_t> kept{0};
            while (kept.back() + 1 < points.size())
            {
                const std::size_t start = kept.back();
                std::size_t best = start + 1;
                for (std::size_t end = start + 2; end < points.size(); ++end)
                {
                    if (FlatDistance(points[end], points[start]) > kLongest)
                    {
                        break;
                    }
                    const Vec3 course = points[end] - points[start];
                    const float square = Dot(course, course) + 1e-9f;
                    const bool isStraight = std::all_of(points.begin() + static_cast<std::ptrdiff_t>(start) + 1,
                                                        points.begin() + static_cast<std::ptrdiff_t>(end), [&](const Vec3& point)
                    {
                        const Vec3 offset = point - points[start];
                        return Length(offset - course * (Dot(offset, course) / square)) <= kError;
                    });
                    if (!isStraight)
                    {
                        break;
                    }
                    best = end;
                }
                kept.push_back(best);
            }
            return kept;
        }

        class MarkPainter
        {
        public:
            MarkPainter(const RoadLines& lines, const RoadShapes& shapes, const Ground& ground)
                : lines_(lines.lines), shapes_(shapes), ground_(ground), junctions_(lines.junctions)
            {
                std::vector<Vec3> points;
                for (std::size_t i = 0; i < lines_.size(); ++i)
                {
                    const RoadLine& line = lines_[i];
                    if (line.kind == RoadKind::Highway)
                    {
                        points.insert(points.end(), line.points.begin(), line.points.end());
                        for (std::size_t j = 0; j < line.Size(); ++j)
                        {
                            highways_.push_back({line.length, (line.left[j] + line.right[j]) / 2.0f});
                        }
                    }
                }
                highwayPoints_ = PointIndex(std::move(points));
                for (const RoadSheet& sheet : shapes.sheets)
                {
                    for (const bake::Area& area : sheet.areas)
                    {
                        if (sheet.kind == RoadKind::Highway && !area.IsEmpty())
                        {
                            highwayAreas_.push_back({&sheet, &area, area.Bounds()});
                        }
                    }
                }
            }

            void Paint(const LandAbove& land, Layer& lines, Layer& sleepers, Layer& stripes, Layer& roadTunnels,
                       Layer& highwayTunnels) const
            {
                for (const RoadLine& line : lines_)
                {
                    ForEachRun(line.isTunnel, [&](std::size_t first, std::size_t end)
                    {
                        if (end - first < 3)
                        {
                            return;
                        }
                        // The next points belong to it as well, so there are no gaps.
                        const Part part{line, first > 0 ? first - 1 : 0, std::min(end + 1, line.Size())};
                        const bool isHighway = line.kind == RoadKind::Highway;
                        if (line.isTunnel[first] != 0)
                        {
                            if (isHighway || line.kind == RoadKind::Road)
                            {
                                PaintTunnel(part, isHighway ? highwayTunnels : roadTunnels);
                            }
                            return;
                        }
                        const auto add = [&land](Layer& layer, const Strip& strip)
                        { layer.AddVisible(strip.Shapes(), land); };
                        if (line.kind == RoadKind::Rail)
                        {
                            for (const Strip& strip : MakeDashes(Course(part.Points()), 5.0f, 5.0f, 1.7f))
                            {
                                add(sleepers, strip);
                            }
                        }
                        else if (isHighway && line.lanes >= 2)
                        {
                            for (const float side : {-0.62f, 0.0f, 0.62f})
                            {
                                for (const Strip& strip : MakeStripe(part, side))
                                {
                                    add(stripes, strip);
                                }
                            }
                        }
                        else if (line.kind == RoadKind::Road && line.lanes >= 2)
                        {
                            for (const Strip& strip : MakeDashes(Course(part.Points()), 3.5f, 6.5f, 0.42f))
                            {
                                if (!IsNearJunction(strip.middle, 13.0f) && !IsOnHighway(strip.middle))
                                {
                                    add(lines, strip);
                                }
                            }
                        }
                    });
                }
            }

        private:
            struct Part
            {
                const RoadLine& line;
                std::size_t first;
                std::size_t end;

                std::vector<Vec3> Points() const
                {
                    return {line.points.begin() + static_cast<std::ptrdiff_t>(first),
                            line.points.begin() + static_cast<std::ptrdiff_t>(end)};
                }
            };

            bool IsNearJunction(const Vec3& place, float distance) const
            {
                bool result = false;
                junctions_.ForEachWithin(place, distance, [&result](std::uint32_t, float) { result = true; });
                return result;
            }

            // Where a street runs into a highway its lines end.
            bool IsOnHighway(const Vec3& place) const
            {
                constexpr float kSameHeight = 2.4f;
                for (const auto& [sheet, area, bounds] : highwayAreas_)
                {
                    if (place.x >= bounds.left && place.x <= bounds.right && place.y >= bounds.bottom && place.y <= bounds.top &&
                        area->Contains(place.x, place.y))
                    {
                        const std::uint32_t nearest = sheet->points.Nearest<1>(place)[0].point;
                        if (std::fabs(sheet->points.Points()[nearest].z - place.z) < kSameHeight)
                        {
                            return true;
                        }
                    }
                }
                return false;
            }

            // Where highways run into each other only the longer one keeps its stripes.
            bool IsOnLongerHighway(const Vec3& place, float length) const
            {
                constexpr float kReach = 11.0f;
                constexpr float kSameHeight = 2.2f;
                constexpr float kBeside = 0.6f;
                bool result = false;
                highwayPoints_.ForEachWithin(place, kReach, [&](std::uint32_t i, float distance)
                {
                    result |= highways_[i].length > length && std::fabs(highwayPoints_.Points()[i].z - place.z) < kSameHeight &&
                              distance - highways_[i].halfWidth <= kBeside;
                });
                return result;
            }

            // An unbroken line beside the middle of a road: `side` is -1 at its right edge and 1 at the left one. Near
            // junctions, where roads run into each other, it ends.
            std::vector<Strip> MakeStripe(const Part& part, float side) const
            {
                constexpr float kWidth = 0.85f;
                constexpr float kJunction = 15.0f;
                const std::vector<Vec3> points = part.Points();
                const std::vector<Vec3> directions = DirectionsOf(points);
                std::vector<Vec3> places;
                std::vector<std::uint8_t> isFree;
                for (std::size_t i = 0; i < points.size(); ++i)
                {
                    const float left = part.line.left[part.first + i];
                    const float right = part.line.right[part.first + i];
                    const float offset = (left - right) / 2.0f + side * (left + right) / 2.0f;
                    places.push_back(points[i] + Vec3{-directions[i].y, directions[i].x, 0.0f} * offset);
                    isFree.push_back(!IsNearJunction(points[i], kJunction) && !IsOnLongerHighway(places[i], part.line.length));
                }
                const auto across = [&](std::size_t i)
                { return Vec3{-directions[i].y, directions[i].x, 0.0f} * (kWidth / 2.0f); };
                const std::vector<std::size_t> kept = Thinned(points);
                std::vector<Strip> result;
                for (std::size_t i = 0; i + 1 < kept.size(); ++i)
                {
                    const std::size_t from = kept[i];
                    const std::size_t to = kept[i + 1];
                    if (std::all_of(isFree.begin() + static_cast<std::ptrdiff_t>(from),
                                    isFree.begin() + static_cast<std::ptrdiff_t>(to) + 1,
                                    [](std::uint8_t value) { return value != 0; }))
                    {
                        result.push_back(MakeStrip(places[from], places[to], across(from), across(to)));
                    }
                }
                return result;
            }

            // Two dashed lines on the land above a tunnel, where no other road covers them.
            void PaintTunnel(const Part& part, Layer& layer) const
            {
                constexpr float kLength = 5.0f;
                constexpr float kGap = 4.0f;
                constexpr float kWidth = 1.0f;
                constexpr int kPieces = 3; // so a dash follows the ground
                const std::vector<Vec3> points = part.Points();
                const std::vector<Vec3> directions = DirectionsOf(points);
                const std::vector<float> distances = DistancesAlong(points);
                float width = part.line.width;
                if (part.line.kind == RoadKind::Highway)
                {
                    std::vector<float> widths;
                    for (std::size_t i = part.first; i < part.end; ++i)
                    {
                        widths.push_back(part.line.left[i] + part.line.right[i]);
                    }
                    std::ranges::sort(widths);
                    width = (widths[(widths.size() - 1) / 2] + widths[widths.size() / 2]) / 2.0f;
                }
                for (const float side : {-1.0f, 1.0f})
                {
                    std::vector<Vec3> beside;
                    for (std::size_t i = 0; i < points.size(); ++i)
                    {
                        beside.push_back(points[i] +
                                         Vec3{-directions[i].y, directions[i].x, 0.0f} * (side * (width / 2.0f - kWidth / 2.0f)));
                    }
                    const Course course(std::move(beside));
                    for (float start = 1.0f; start < course.Length() - kLength; start += kLength + kGap)
                    {
                        for (int i = 0; i < kPieces; ++i)
                        {
                            const Vec3 from = course.At(start + static_cast<float>(i) * kLength / kPieces);
                            const Vec3 to = course.At(start + static_cast<float>(i + 1) * kLength / kPieces);
                            PaintOnGround(from, to, kWidth, layer);
                        }
                    }
                }
            }

            void PaintOnGround(const Vec3& from, const Vec3& to, float width, Layer& layer) const
            {
                constexpr float kSteepest = 2.6f; // meters of height over one piece
                const Vec3 middle = (from + to) * 0.5f;
                const int x = PixelOf(middle.x);
                const int y = PixelOf(middle.y);
                for (int ny = y - 1; ny <= y + 1; ++ny)
                {
                    for (int nx = x - 1; nx <= x + 1; ++nx)
                    {
                        if (shapes_.mask.Near(nx, ny) != 0)
                        {
                            return;
                        }
                    }
                }
                const Vec3 across = Across(from, to, width / 2.0f);
                Strip strip = MakeStrip(from, to, across, across);
                float lowest = 1e9f;
                float highest = -1e9f;
                for (Vec3& corner : strip.corners)
                {
                    corner.z = ground_.HeightAt(corner) + kLift;
                    lowest = std::min(lowest, corner.z);
                    highest = std::max(highest, corner.z);
                }
                if (highest - lowest < kSteepest)
                {
                    for (const Shape& shape : strip.Shapes())
                    {
                        layer.Add(shape);
                    }
                }
            }

            struct HighwayPoint
            {
                float length; // of its line
                float halfWidth;
            };

            struct HighwayArea
            {
                const RoadSheet* sheet;
                const bake::Area* area;
                bake::Rectangle bounds;
            };

            const std::vector<RoadLine>& lines_;
            const RoadShapes& shapes_;
            const Ground& ground_;
            PointIndex junctions_;
            PointIndex highwayPoints_;
            std::vector<HighwayPoint> highways_; // for each of these points
            std::vector<HighwayArea> highwayAreas_;
        };

        // A dirt road is lighter than grass and darker than sand.
        std::uint32_t DirtColorAt(const ZoneMap& zones, const Vec3& place)
        {
            const Zone zone = zones.FarZoneAt(place);
            const bool isSandy = zone == Zone::Desert || zone == Zone::Sand || zone == Zone::Earth || zone == Zone::RedRock;
            return PackColor(isSandy ? palette::kDirtRoadOnSand : palette::kDirtRoad);
        }
    }

    void AddRoads(const RoadLines& lines, const RoadShapes& shapes, const Ground& ground, const HeightMap& surface,
                  const ZoneMap& zones, const Workers& workers, bake::SceneBuilder& scene)
    {
        const LandAbove land(surface);
        Layer roads(map::Layer::Roads, palette::kRoad);
        Layer highways(map::Layer::Highways, palette::kHighway);
        Layer edges(map::Layer::HighwayEdges, palette::kHighwayEdge);
        Layer rails(map::Layer::Tracks, palette::kRail);
        Layer dirt(map::Layer::Tracks, palette::kDirtRoad);
        for (const RoadSheet& sheet : shapes.sheets)
        {
            edges.AddVisible(sheet.edge, land);
            if (sheet.kind != RoadKind::Dirt)
            {
                (sheet.kind == RoadKind::Rail      ? rails
                 : sheet.kind == RoadKind::Highway ? highways
                                                   : roads)
                    .AddVisible(sheet.triangles, land);
                continue;
            }
            for (const Shape& shape : sheet.triangles)
            {
                if (!land.Hides(shape))
                {
                    dirt.Add(land.Lifted(shape),
                             {DirtColorAt(zones, shape[0]), DirtColorAt(zones, shape[1]), DirtColorAt(zones, shape[2])});
                }
            }
        }

        constexpr std::uint32_t kFaint = 225;
        Layer laneLines(map::Layer::Lines, palette::kLane);
        Layer sleepers(map::Layer::Lines, palette::kSleepers);
        Layer stripes(map::Layer::Stripes, palette::kStripe);
        Layer roadTunnels(map::Layer::Tunnels, palette::kRoad, kFaint);
        Layer highwayTunnels(map::Layer::Tunnels, palette::kHighway, kFaint);
        MarkPainter(lines, shapes, ground).Paint(land, laneLines, sleepers, stripes, roadTunnels, highwayTunnels);
        for (const Layer* layer : {&dirt, &rails, &roads, &edges, &highways, &stripes, &sleepers, &laneLines, &roadTunnels,
                                   &highwayTunnels})
        {
            layer->PutInto(scene, map::Detail::Full);
        }

        Layer farRoads(map::Layer::FarRoads, palette::kRoad);
        Layer farHighways(map::Layer::FarHighways, palette::kHighway);
        for (const Shape& shape : shapes.farRoads)
        {
            farRoads.Add(shape);
        }
        for (const Shape& shape : shapes.farHighways)
        {
            farHighways.Add(shape);
        }
        farRoads.PutInto(scene, map::Detail::Far);
        farHighways.PutInto(scene, map::Detail::Far);
        scene.Pack(workers);
    }
}
