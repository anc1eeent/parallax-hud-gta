#include "games/sa/bake/ZoneCutter.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <tuple>
#include <utility>

#include "core/bake/Filters.h"

namespace parallax::sa::baker
{
    namespace
    {
        constexpr float kShore = 127.0f; // the value of the land where it meets the water
        constexpr float kLongestStep = 0.2f;

        Vec3 Middle(const Vec3& a, const Vec3& b)
        {
            return (a + b) * 0.5f;
        }

        // The triangles on both sides of an edge see its ends in different orders. This one is always the same.
        bool IsBefore(const Vec3& a, const Vec3& b)
        {
            return std::tie(a.x, a.y, a.z) < std::tie(b.x, b.y, b.z);
        }

        // Twice the area as seen from above, negative if the corners run clockwise.
        float FlatArea(const Vec3& a, const Vec3& b, const Vec3& c)
        {
            return (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
        }

        // The place of a point on the plane of a triangle.
        Vec3 OnPlaneOf(const Shape& triangle, const Vec3& point)
        {
            const auto& [a, b, c] = triangle;
            const float area = FlatArea(a, b, c);
            const float shareB = FlatArea(a, point, c) / area;
            const float shareC = FlatArea(a, b, point) / area;
            return {point.x, point.y, a.z + (b.z - a.z) * shareB + (c.z - a.z) * shareC};
        }

        // Adds triangles one by one and takes all of them back if one is turned over.
        class Pieces
        {
        public:
            Pieces(const Shape& whole, ZonedTriangles& result)
                : result_(result), start_(result.shapes.size()), isLeft_(FlatArea(whole[0], whole[1], whole[2]) > 0.0f)
            {
            }

            void Add(const Vec3& a, const Vec3& b, const Vec3& c, std::uint8_t label)
            {
                isGood_ = isGood_ && (FlatArea(a, b, c) > 0.0f) == isLeft_;
                result_.shapes.push_back({a, b, c});
                result_.zones.push_back(label);
            }

            bool Finish()
            {
                if (!isGood_)
                {
                    result_.shapes.resize(start_);
                    result_.zones.resize(start_);
                }
                return isGood_;
            }

        private:
            ZonedTriangles& result_;
            std::size_t start_;
            bool isLeft_;
            bool isGood_ = true;
        };
    }

    ZoneCutter::ZoneCutter(ZoneFields fields, Grid<std::uint8_t> land, const Grid<float>& town, const CutPrecision& precision,
                           const Window& core)
        : fields_(std::move(fields)), precision_(precision), cell_(static_cast<float>(fields_.cell)),
          low_{kMapStart + static_cast<float>(core.left), kMapStart + static_cast<float>(core.bottom)},
          high_{kMapStart + static_cast<float>(core.right), kMapStart + static_cast<float>(core.top)}, land_(std::move(land)),
          labels_(land_.Width(), land_.Height()), longest_(land_.Width(), land_.Height())
    {
        for (std::size_t i = 0; i < labels_.Size(); ++i)
        {
            labels_.Data()[i] = land_.Data()[i] >= static_cast<std::uint8_t>(kShore) ? fields_.zones.Data()[i] : kUnderWater;
            const float longest =
                std::lerp(precision_.longestInWild, precision_.longestInTown, town.Empty() ? 0.0f : town.Data()[i]);
            longest_.Data()[i] = static_cast<std::uint8_t>(longest / kLongestStep);
        }
        Mask border(labels_.Width(), labels_.Height());
        for (int y = 0; y < labels_.Height(); ++y)
        {
            const std::uint8_t* row = labels_.Row(y);
            const std::uint8_t* below = labels_.Row(std::max(y - 1, 0));
            const std::uint8_t* above = labels_.Row(std::min(y + 1, labels_.Height() - 1));
            std::uint8_t* out = border.Row(y);
            for (int x = 0; x < labels_.Width(); ++x)
            {
                out[x] = row[x] != below[x] || row[x] != above[x];
            }
            for (int x = 1; x < labels_.Width(); ++x)
            {
                const std::uint8_t differs = row[x] != row[x - 1];
                out[x] |= differs;
                out[x - 1] |= differs;
            }
        }
        toBorder_ = bake::DistanceTo(border, 1e6f);
    }

    ZoneCutter::Spot ZoneCutter::SpotOf(const Vec3& place) const
    {
        const float x = std::clamp((place.x - kMapStart) / cell_ - static_cast<float>(fields_.window.left) - 0.5f, 0.0f,
                                   static_cast<float>(labels_.Width()) - 1.01f);
        const float y = std::clamp((place.y - kMapStart) / cell_ - static_cast<float>(fields_.window.bottom) - 0.5f, 0.0f,
                                   static_cast<float>(labels_.Height()) - 1.01f);
        const int column = static_cast<int>(x);
        const int row = static_cast<int>(y);
        return {static_cast<std::size_t>(row) * labels_.Width() + column, x - static_cast<float>(column),
                y - static_cast<float>(row)};
    }

    float ZoneCutter::Sample(const Grid<std::uint8_t>& picture, const Spot& spot) const
    {
        if (picture.Empty())
        {
            return 0.0f;
        }
        const std::uint8_t* row = picture.Data() + spot.pixel;
        const std::uint8_t* next = row + picture.Width();
        const float low = static_cast<float>(row[0]) + static_cast<float>(row[1] - row[0]) * spot.right;
        const float high = static_cast<float>(next[0]) + static_cast<float>(next[1] - next[0]) * spot.right;
        return low + (high - low) * spot.up;
    }

    std::uint8_t ZoneCutter::ZoneAt(const Spot& spot) const
    {
        // One of the four pixels around knows the answer.
        const std::uint8_t* row = fields_.zones.Data() + spot.pixel;
        const std::uint8_t* next = row + labels_.Width();
        const std::array<std::uint8_t, 4> zones{row[0], row[1], next[0], next[1]};
        std::uint8_t best = zones[0];
        if (best == zones[1] && best == zones[2] && best == zones[3])
        {
            return best;
        }
        float strength = -1.0f;
        for (std::size_t i = 0; i < zones.size(); ++i)
        {
            const float own = Sample(fields_.strengths[zones[i]], spot);
            // With equal strengths the first zone wins, whichever pixel it comes from.
            if (own > strength || (own == strength && zones[i] < best))
            {
                strength = own;
                best = zones[i];
            }
        }
        return best;
    }

    std::uint8_t ZoneCutter::ZoneAt(const Vec3& place) const
    {
        return ZoneAt(SpotOf(place));
    }

    std::uint8_t ZoneCutter::LabelAt(const Vec3& place) const
    {
        const Spot spot = SpotOf(place);
        const std::uint8_t* row = labels_.Data() + spot.pixel;
        const std::uint8_t* next = row + labels_.Width();
        if (row[0] == row[1] && row[0] == next[0] && row[0] == next[1])
        {
            return row[0];
        }
        return Sample(land_, spot) >= kShore ? ZoneAt(spot) : kUnderWater;
    }

    float ZoneCutter::Difference(const Vec3& place, std::uint8_t label, std::uint8_t other) const
    {
        const Spot spot = SpotOf(place);
        if (label == kUnderWater || other == kUnderWater)
        {
            const float land = Sample(land_, spot) - kShore;
            return label == kUnderWater ? -land : land;
        }
        return Sample(fields_.strengths[label], spot) - Sample(fields_.strengths[other], spot);
    }

    bool ZoneCutter::TouchesCore(const Shape& triangle) const
    {
        const auto& [a, b, c] = triangle;
        return std::max({a.x, b.x, c.x}) >= low_.x && std::min({a.x, b.x, c.x}) <= high_.x &&
               std::max({a.y, b.y, c.y}) >= low_.y && std::min({a.y, b.y, c.y}) <= high_.y;
    }

    bool ZoneCutter::MustSplit(const Vec3& a, const Vec3& b) const
    {
        const float length = FlatDistance(a, b);
        if (length > precision_.longest)
        {
            return true;
        }
        const Vec3 middle = Middle(a, b);
        const int x = std::clamp(PixelOf(middle.x, cell_) - fields_.window.left, 0, labels_.Width() - 1);
        const int y = std::clamp(PixelOf(middle.y, cell_) - fields_.window.bottom, 0, labels_.Height() - 1);
        if (toBorder_.At(x, y) * cell_ >= length * 0.5f + cell_)
        {
            return false;
        }
        return length > static_cast<float>(longest_.At(x, y)) * kLongestStep ||
               (length > precision_.shortest && HasSeveralBorders(a, b, length));
    }

    bool ZoneCutter::HasSeveralBorders(const Vec3& a, const Vec3& b, float length) const
    {
        const Vec3& from = IsBefore(a, b) ? a : b;
        const Vec3& to = IsBefore(a, b) ? b : a;
        const int steps = static_cast<int>(std::ceil(length / cell_));
        std::uint8_t last = LabelAt(from);
        int borders = 0;
        for (int i = 1; i <= steps; ++i)
        {
            const std::uint8_t label = LabelAt(from + (to - from) * (static_cast<float>(i) / static_cast<float>(steps)));
            borders += label != last;
            last = label;
        }
        return borders > 1;
    }

    Vec3 ZoneCutter::Crossing(const Vec3& a, std::uint8_t labelA, const Vec3& b, std::uint8_t labelB) const
    {
        if (!IsBefore(a, b))
        {
            return Crossing(b, labelB, a, labelA);
        }
        // Halve the edge around the border, and in the end look where the two zones are equally strong.
        constexpr int kHalvings = 4;
        float low = 0.0f;
        float high = 1.0f;
        float atLow = Difference(a, labelA, labelB);
        float atHigh = Difference(b, labelA, labelB);
        for (int i = 0; i < kHalvings; ++i)
        {
            const float middle = (low + high) * 0.5f;
            const float value = Difference(a + (b - a) * middle, labelA, labelB);
            (value > 0.0f ? low : high) = middle;
            (value > 0.0f ? atLow : atHigh) = value;
        }
        const float share = atLow > atHigh ? std::clamp(atLow / (atLow - atHigh), 0.0f, 1.0f) : 0.5f;
        return a + (b - a) * (low + (high - low) * share);
    }

    void ZoneCutter::Follow(const Vec3& from, const Vec3& to, std::uint8_t label, std::uint8_t other, int depth,
                            std::vector<Vec3>& points) const
    {
        const float length = FlatDistance(from, to);
        if (depth == 0 || length < precision_.shortest)
        {
            return;
        }
        const Vec3 middle = Middle(from, to);
        const Vec3 across{(from.y - to.y) / length, (to.x - from.x) / length};
        const float here = Difference(middle, label, other);
        // The border lies on the side where the difference goes to the other sign.
        float reached = 0.0f;
        float beyond = 0.0f;
        for (const float direction : {1.0f, -1.0f})
        {
            const float value = Difference(middle + across * (direction * precision_.error), label, other);
            if ((value > 0.0f) != (here > 0.0f))
            {
                return; // close enough
            }
            if (std::fabs(value) < std::fabs(here))
            {
                reached = direction * precision_.error;
                beyond = direction * length * 0.5f;
            }
        }
        if (beyond == 0.0f || (Difference(middle + across * beyond, label, other) > 0.0f) == (here > 0.0f))
        {
            return;
        }
        constexpr int kHalvings = 5;
        for (int i = 0; i < kHalvings; ++i)
        {
            const float half = (reached + beyond) * 0.5f;
            const bool isBefore = (Difference(middle + across * half, label, other) > 0.0f) == (here > 0.0f);
            (isBefore ? reached : beyond) = half;
        }
        const Vec3 point = middle + across * ((reached + beyond) * 0.5f);
        Follow(from, point, label, other, depth - 1, points);
        points.push_back(point);
        Follow(point, to, label, other, depth - 1, points);
    }

    void ZoneCutter::CutOffCorner(const Shape& triangle, std::uint8_t label, std::uint8_t other, ZonedTriangles& result) const
    {
        // The first corner lies in one zone, the others in another one.
        const auto& [a, b, c] = triangle;
        const Vec3 p = Crossing(a, label, b, other);
        const Vec3 q = Crossing(c, other, a, label);

        // On a wall the border is as good as a straight line.
        constexpr float kWall = 0.2f;
        constexpr int kDepth = 2;
        std::vector<Vec3> line{p};
        if (std::fabs(FlatArea(a, b, c)) > kWall * Length(Cross(b - a, c - a)))
        {
            Follow(p, q, label, other, kDepth, line);
            for (std::size_t i = 1; i < line.size(); ++i)
            {
                line[i] = OnPlaneOf(triangle, line[i]);
            }
        }
        line.push_back(q);
        if (line.size() > 2)
        {
            Pieces pieces(triangle, result);
            const std::size_t turn = line.size() / 2;
            pieces.Add(b, c, line[turn], other);
            for (std::size_t i = 0; i + 1 < line.size(); ++i)
            {
                pieces.Add(a, line[i], line[i + 1], label);
                pieces.Add(i < turn ? b : c, line[i + 1], line[i], other);
            }
            if (pieces.Finish())
            {
                return;
            }
        }
        result.shapes.insert(result.shapes.end(), {Shape{a, p, q}, Shape{p, b, c}, Shape{p, c, q}});
        result.zones.insert(result.zones.end(), {label, other, other});
    }

    void ZoneCutter::CutAroundPoint(const Shape& triangle, const std::array<std::uint8_t, 3>& labels,
                                    ZonedTriangles& result) const
    {
        const auto& [a, b, c] = triangle;
        const std::array<Vec3, 3> crossings{Crossing(a, labels[0], b, labels[1]), Crossing(b, labels[1], c, labels[2]),
                                            Crossing(c, labels[2], a, labels[0])};
        const Vec3 middle = (crossings[0] + crossings[1] + crossings[2]) * (1.0f / 3.0f);

        // Look for the place where all three zones are equally strong, along the slopes of their differences.
        Vec3 point = middle;
        for (int round = 0; round < 4; ++round)
        {
            const float step = 0.5f * cell_;
            const float first = Difference(point, labels[0], labels[1]);
            const float second = Difference(point, labels[0], labels[2]);
            const Vec3 east = point + Vec3{step, 0.0f, 0.0f};
            const Vec3 north = point + Vec3{0.0f, step, 0.0f};
            const float firstEast = (Difference(east, labels[0], labels[1]) - first) / step;
            const float firstNorth = (Difference(north, labels[0], labels[1]) - first) / step;
            const float secondEast = (Difference(east, labels[0], labels[2]) - second) / step;
            const float secondNorth = (Difference(north, labels[0], labels[2]) - second) / step;
            const float determinant = firstEast * secondNorth - firstNorth * secondEast;
            if (std::fabs(determinant) < 1.0f)
            {
                break;
            }
            point.x -= (first * secondNorth - second * firstNorth) / determinant;
            point.y -= (second * firstEast - first * secondEast) / determinant;
        }
        const auto add = [&](auto& target, const Vec3& at)
        {
            for (std::size_t i = 0; i < 3; ++i)
            {
                target(triangle[i], crossings[i], at, labels[i]);
                target(triangle[i], at, crossings[(i + 2) % 3], labels[i]);
            }
        };
        if (FlatArea(a, b, c) != 0.0f)
        {
            Pieces pieces(triangle, result);
            const auto careful = [&pieces](const Vec3& p, const Vec3& q, const Vec3& r, std::uint8_t label)
            { pieces.Add(p, q, r, label); };
            add(careful, OnPlaneOf(triangle, point));
            if (pieces.Finish())
            {
                return;
            }
        }
        const auto simple = [&result](const Vec3& p, const Vec3& q, const Vec3& r, std::uint8_t label)
        {
            result.shapes.push_back({p, q, r});
            result.zones.push_back(label);
        };
        add(simple, middle);
    }

    void ZoneCutter::CutSmall(const Shape& triangle, ZonedTriangles& result) const
    {
        const std::array<std::uint8_t, 3> labels{LabelAt(triangle[0]), LabelAt(triangle[1]), LabelAt(triangle[2])};
        if (labels[0] == labels[1] && labels[1] == labels[2])
        {
            result.shapes.push_back(triangle);
            result.zones.push_back(labels[0]);
            return;
        }
        for (std::size_t i = 0; i < 3; ++i)
        {
            const std::size_t j = (i + 1) % 3;
            const std::size_t k = (i + 2) % 3;
            if (labels[j] == labels[k])
            {
                CutOffCorner({triangle[i], triangle[j], triangle[k]}, labels[i], labels[j], result);
                return;
            }
        }
        CutAroundPoint(triangle, labels, result);
    }

    void ZoneCutter::CutFurther(const Shape& triangle, int depth, ZonedTriangles& result) const
    {
        if (!TouchesCore(triangle))
        {
            return;
        }
        constexpr int kDeepest = 14;
        const auto& [a, b, c] = triangle;
        const std::array<bool, 3> split{depth < kDeepest && MustSplit(a, b), depth < kDeepest && MustSplit(b, c),
                                        depth < kDeepest && MustSplit(c, a)};
        const int count = split[0] + split[1] + split[2];
        if (count == 0)
        {
            CutSmall(triangle, result);
            return;
        }
        if (count == 3)
        {
            const Vec3 ab = Middle(a, b);
            const Vec3 bc = Middle(b, c);
            const Vec3 ca = Middle(c, a);
            CutFurther({a, ab, ca}, depth + 1, result);
            CutFurther({ab, b, bc}, depth + 1, result);
            CutFurther({ca, bc, c}, depth + 1, result);
            CutFurther({ab, bc, ca}, depth + 1, result);
            return;
        }
        for (std::size_t i = 0; i < 3; ++i)
        {
            const Vec3& p = triangle[i];
            const Vec3& q = triangle[(i + 1) % 3];
            const Vec3& r = triangle[(i + 2) % 3];
            if (count == 1 && split[i])
            {
                const Vec3 middle = Middle(p, q);
                CutFurther({p, middle, r}, depth + 1, result);
                CutFurther({middle, q, r}, depth + 1, result);
                return;
            }
            if (count == 2 && !split[i])
            {
                const Vec3 qr = Middle(q, r);
                const Vec3 rp = Middle(r, p);
                CutFurther({qr, r, rp}, depth + 1, result);
                // The rest has four corners. Its shorter diagonal makes the better triangles.
                if (Length(p - qr) < Length(q - rp))
                {
                    CutFurther({p, q, qr}, depth + 1, result);
                    CutFurther({p, qr, rp}, depth + 1, result);
                }
                else
                {
                    CutFurther({p, q, rp}, depth + 1, result);
                    CutFurther({q, qr, rp}, depth + 1, result);
                }
                return;
            }
        }
    }

    void ZoneCutter::Cut(const Shape& triangle, ZonedTriangles& result) const
    {
        CutFurther(triangle, 0, result);
    }
}
