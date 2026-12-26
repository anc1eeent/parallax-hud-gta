#include "games/sa/bake/RoadShapes.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <iterator>
#include <limits>
#include <map>
#include <set>
#include <span>
#include <unordered_map>
#include <utility>

namespace parallax::sa::baker
{
    namespace
    {
        using bake::Area;
        using bake::PointIndex;
        using bake::Rectangle;

        // Gaps up to twice this wide between roads of one kind are closed, in meters.
        float GapOf(RoadKind kind)
        {
            switch (kind)
            {
            case RoadKind::Highway:
                return 5.0f;
            case RoadKind::Road:
                return 3.4f;
            case RoadKind::Dirt:
                return 2.0f;
            case RoadKind::Rail:
                break;
            }
            return 0.5f;
        }

        // Cuts off the little hook with which the network of the game turns back at the end of a highway in the desert.
        void TrimHook(std::vector<RoadLine>& lines)
        {
            constexpr Vec3 kHook{813.0f, 1709.0f, 0.0f};
            constexpr float kReach = 17.0f;
            for (RoadLine& line : lines)
            {
                std::vector<std::uint8_t> isAway(line.Size());
                std::ranges::transform(line.points, isAway.begin(),
                                       [&](const Vec3& point) { return FlatDistance(point, kHook) > kReach ? 1 : 0; });
                if (line.kind == RoadKind::Rail || !std::ranges::contains(isAway, 0))
                {
                    continue;
                }
                std::size_t bestFirst = 0;
                std::size_t bestEnd = 0;
                ForEachRun(isAway, [&](std::size_t first, std::size_t end)
                {
                    if (isAway[first] != 0 && end - first > bestEnd - bestFirst)
                    {
                        bestFirst = first;
                        bestEnd = end;
                    }
                });
                const auto keep = [&](auto& values)
                {
                    values.erase(values.begin() + static_cast<std::ptrdiff_t>(bestEnd), values.end());
                    values.erase(values.begin(), values.begin() + static_cast<std::ptrdiff_t>(bestFirst));
                };
                keep(line.points);
                keep(line.left);
                keep(line.right);
                keep(line.isTunnel);
            }
            std::erase_if(lines, [](const RoadLine& line) { return line.Size() < 2; });
        }

        // Decides which roads lie on the ground and which pass above others.
        class SheetFinder
        {
        public:
            explicit SheetFinder(std::vector<RoadLine>& lines) : lines_(lines)
            {
                std::vector<Vec3> points;
                for (std::uint32_t i = 0; i < lines.size(); ++i)
                {
                    const RoadLine& line = lines[i];
                    const std::vector<Vec3> directions = DirectionsOf(line.points);
                    const auto count = static_cast<std::uint32_t>(line.Size());
                    // Every line consists of pieces of 30 meters.
                    const std::uint32_t pieces = std::max<std::uint32_t>((count + kPieceSize / 2) / kPieceSize, 1);
                    first_.push_back(static_cast<std::uint32_t>(points.size()));
                    for (std::uint32_t j = 0; j < count; ++j)
                    {
                        lineOf_.push_back(i);
                        pieceOf_.push_back(static_cast<std::uint32_t>(lineOfPiece_.size()) +
                                           std::min(j / kPieceSize, pieces - 1));
                        reach_.push_back(std::max(line.left[j], line.right[j]) + GapOf(line.kind));
                    }
                    lineOfPiece_.insert(lineOfPiece_.end(), pieces, i);
                    points.insert(points.end(), line.points.begin(), line.points.end());
                    directions_.insert(directions_.end(), directions.begin(), directions.end());
                }
                first_.push_back(static_cast<std::uint32_t>(points.size()));
                index_ = PointIndex(std::move(points));
            }

            void Find()
            {
                FindNeighbors();
                Choose();
                for (std::size_t i = 0; i < lines_.size(); ++i)
                {
                    lines_[i].sheet.resize(lines_[i].Size());
                    for (std::size_t j = 0; j < lines_[i].Size(); ++j)
                    {
                        lines_[i].sheet[j] = sheets_[pieceOf_[first_[i] + j]];
                    }
                }
            }

        private:
            static constexpr std::uint32_t kPieceSize = 10;

            // The piece of the point that is some steps further along the line.
            std::uint32_t PieceAt(std::uint32_t point, int steps) const
            {
                const std::uint32_t line = lineOf_[point];
                const int place = std::clamp(static_cast<int>(point) + steps, static_cast<int>(first_[line]),
                                             static_cast<int>(first_[line + 1]) - 1);
                return pieceOf_[place];
            }

            void FindNeighbors()
            {
                constexpr float kCrossing = 24.0f;
                constexpr float kBeside = 34.0f;
                const std::vector<Vec3>& points = index_.Points();
                crossing_.resize(lineOfPiece_.size());
                beside_.resize(lineOfPiece_.size());
                isAbove_.resize(lineOfPiece_.size());
                for (std::uint32_t i = 0; i < points.size(); ++i)
                {
                    index_.ForEachWithin(points[i], kBeside, [&](std::uint32_t j, float distance)
                    {
                        if (j <= i || distance >= reach_[i] + reach_[j] + 1.0f)
                        {
                            return;
                        }
                        const float higher = points[i].z - points[j].z;
                        // On one steep road the points above and below are its own, and not a crossing.
                        const bool isOther = lineOf_[i] != lineOf_[j] || j - i > 14;
                        if (std::fabs(higher) > 2.4f && isOther && distance <= kCrossing)
                        {
                            const std::uint32_t upper = higher > 0.0f ? i : j;
                            const std::uint32_t lower = higher > 0.0f ? j : i;
                            isAbove_[pieceOf_[upper]] = 1;
                            for (const int steps : {-5, 0, 5})
                            {
                                Connect(crossing_, PieceAt(upper, steps), pieceOf_[lower]);
                                Connect(crossing_, PieceAt(lower, steps), pieceOf_[upper]);
                            }
                        }
                        // Roads side by side at one height stay on one sheet, so the gap between them can close.
                        const Vec3 way = points[j] - points[i];
                        const float along = way.x * directions_[i].x + way.y * directions_[i].y;
                        if (lineOf_[i] != lineOf_[j] && std::fabs(higher) < 1.5f && std::fabs(along) < 4.0f &&
                            std::fabs(Dot(directions_[i], directions_[j])) > 0.9f)
                        {
                            Connect(beside_, pieceOf_[i], pieceOf_[j]);
                        }
                    });
                }
            }

            static void Connect(std::vector<std::set<std::uint32_t>>& neighbors, std::uint32_t a, std::uint32_t b)
            {
                if (a != b)
                {
                    neighbors[a].insert(b);
                    neighbors[b].insert(a);
                }
            }

            // The pieces before and after a piece on its own line.
            std::vector<std::uint32_t> Along(std::uint32_t piece) const
            {
                std::vector<std::uint32_t> result;
                if (piece > 0 && lineOfPiece_[piece - 1] == lineOfPiece_[piece])
                {
                    result.push_back(piece - 1);
                }
                if (piece + 1 < lineOfPiece_.size() && lineOfPiece_[piece + 1] == lineOfPiece_[piece])
                {
                    result.push_back(piece + 1);
                }
                return result;
            }

            bool IsFree(std::uint32_t piece, int sheet) const
            {
                return std::ranges::none_of(crossing_[piece], [&](std::uint32_t other) { return sheets_[other] == sheet; });
            }

            int LowestFree(std::uint32_t piece) const
            {
                int sheet = 0;
                while (!IsFree(piece, sheet))
                {
                    ++sheet;
                }
                return sheet;
            }

            // Pieces get sheets like the countries on a map get colors: pieces that cross never share one, and neighbors
            // do if they can.
            void Choose()
            {
                const auto count = static_cast<std::uint32_t>(lineOfPiece_.size());
                sheets_.assign(count, 0);
                for (std::uint32_t piece = 0; piece < count; ++piece)
                {
                    if (isAbove_[piece] == 0 || IsFree(piece, sheets_[piece]))
                    {
                        continue;
                    }
                    std::vector<std::uint32_t> neighbors = Along(piece);
                    neighbors.insert(neighbors.end(), beside_[piece].begin(), beside_[piece].end());
                    int sheet = 0;
                    for (const std::uint32_t neighbor : neighbors)
                    {
                        if (sheets_[neighbor] > 0 && IsFree(piece, sheets_[neighbor]))
                        {
                            sheet = sheets_[neighbor];
                            break;
                        }
                    }
                    sheets_[piece] = sheet > 0 ? sheet : LowestFree(piece);
                }
                for (std::uint32_t piece = 0; piece < count; ++piece)
                {
                    if (!IsFree(piece, sheets_[piece]))
                    {
                        sheets_[piece] = LowestFree(piece);
                    }
                }
                // Then every piece looks at its neighbors and joins the most of them, if nothing is in the way.
                constexpr int kRounds = 3;
                for (int round = 0; round < kRounds; ++round)
                {
                    for (std::uint32_t piece = 0; piece < count; ++piece)
                    {
                        std::map<int, int> votes;
                        for (const std::uint32_t neighbor : Along(piece))
                        {
                            votes[sheets_[neighbor]] += 2;
                        }
                        for (const std::uint32_t neighbor : beside_[piece])
                        {
                            ++votes[sheets_[neighbor]];
                        }
                        if (votes.empty())
                        {
                            continue;
                        }
                        const auto best = std::ranges::max_element(votes, {}, [](const auto& vote) { return vote.second; });
                        const auto own = votes.find(sheets_[piece]);
                        const int ownVotes = own == votes.end() ? 0 : own->second;
                        if (best->first != sheets_[piece] && best->second > ownVotes && IsFree(piece, best->first))
                        {
                            sheets_[piece] = best->first;
                        }
                    }
                }
            }

            std::vector<RoadLine>& lines_;
            PointIndex index_; // of the points of all lines
            std::vector<std::uint32_t> first_; // the first point of each line
            std::vector<std::uint32_t> lineOf_;
            std::vector<std::uint32_t> pieceOf_;
            std::vector<float> reach_;
            std::vector<Vec3> directions_;
            std::vector<std::uint32_t> lineOfPiece_;
            std::vector<std::set<std::uint32_t>> crossing_; // pieces that pass above or below
            std::vector<std::set<std::uint32_t>> beside_;
            std::vector<std::uint8_t> isAbove_;
            std::vector<int> sheets_;
        };

        // Where a highway goes on as an ordinary road, it narrows to the width of that road.
        void NarrowEnds(std::vector<RoadLine>& lines)
        {
            constexpr float kLength = 30.0f;
            constexpr float kHalf = 4.9f;
            constexpr float kNear = 15.0f;
            std::vector<Vec3> points;
            std::vector<std::size_t> lineOf;
            for (std::size_t i = 0; i < lines.size(); ++i)
            {
                if (lines[i].kind == RoadKind::Highway)
                {
                    points.insert(points.end(), lines[i].points.begin(), lines[i].points.end());
                    lineOf.resize(points.size(), i);
                }
            }
            const PointIndex index(std::move(points));
            for (std::size_t i = 0; i < lines.size(); ++i)
            {
                RoadLine& line = lines[i];
                if (line.kind != RoadKind::Highway)
                {
                    continue;
                }
                const std::vector<float> along = DistancesAlong(line.points);
                for (const std::size_t side : {0, 1})
                {
                    const std::size_t end = side == 0 ? 0 : line.Size() - 1;
                    bool goesOn = line.isTunnel[end] != 0 || line.isCut[side];
                    index.ForEachWithin(line.points[end], kNear, [&](std::uint32_t point, float distance)
                    {
                        const float higher = index.Points()[point].z - line.points[end].z;
                        goesOn |= lineOf[point] != i && std::hypot(distance, higher) <= kNear;
                    });
                    if (goesOn)
                    {
                        continue;
                    }
                    for (std::size_t j = 0; j < line.Size(); ++j)
                    {
                        const float t = std::clamp((side == 0 ? along[j] : along.back() - along[j]) / kLength, 0.0f, 1.0f);
                        const float share = t * t * (3.0f - 2.0f * t);
                        for (float* half : {&line.left[j], &line.right[j]})
                        {
                            *half = *half > kHalf ? kHalf + (*half - kHalf) * share : *half;
                        }
                    }
                }
            }
        }

        // The numbers of the points that a line needs so it never leaves its course by more than the tolerance.
        std::vector<std::size_t> Thinned(std::span<const Vec3> points, float tolerance, float longest)
        {
            std::vector<std::size_t> kept{0};
            for (std::size_t i = 0; i + 1 < points.size();)
            {
                std::size_t best = i + 1;
                for (std::size_t j = std::min(i + 2, points.size() - 1); j < points.size(); ++j)
                {
                    if (FlatDistance(points[j], points[i]) > longest)
                    {
                        break;
                    }
                    const Vec3 way = points[j] - points[i];
                    const float square = Dot(way, way) + 1e-9f;
                    float farthest = 0.0f;
                    for (std::size_t k = i + 1; k < j; ++k)
                    {
                        const Vec3 to = points[k] - points[i];
                        farthest = std::max(farthest, Length(to - way * (Dot(to, way) / square)));
                    }
                    if (farthest > tolerance)
                    {
                        break;
                    }
                    best = j;
                }
                i = best;
                kept.push_back(i);
            }
            return kept;
        }

        // A part of a line that lies on one sheet.
        struct Stretch
        {
            const RoadLine* line;
            std::size_t first;
            std::size_t end;

            std::span<const Vec3> Points() const
            {
                return std::span(line->points).subspan(first, end - first);
            }
        };

        // The area of a road: as wide on each side as the tarmac, and round at its ends.
        Area AreaOf(const Stretch& stretch)
        {
            constexpr float kTolerance = 0.07f;
            constexpr float kLongest = 45.0f;
            const std::span<const Vec3> points = stretch.Points();
            const std::vector<std::size_t> kept = Thinned(points, kTolerance, kLongest);
            if (kept.size() < 2)
            {
                return {};
            }
            const std::vector<Vec3> directions = DirectionsOf({points.begin(), points.end()});
            std::vector<Vec3> left;
            std::vector<Vec3> right;
            std::vector<Vec3> middle;
            float narrowest = std::numeric_limits<float>::max();
            for (std::size_t i = 0; i < points.size(); ++i)
            {
                narrowest = std::min({narrowest, stretch.line->left[stretch.first + i], stretch.line->right[stretch.first + i]});
            }
            for (const std::size_t i : kept)
            {
                const Vec3 across{-directions[i].y, directions[i].x, 0.0f};
                left.push_back(points[i] + across * stretch.line->left[stretch.first + i]);
                right.push_back(points[i] - across * stretch.line->right[stretch.first + i]);
                middle.push_back(points[i]);
            }
            const bool isRail = stretch.line->kind == RoadKind::Rail;
            std::vector<Area> parts{Area::FromLine(middle, narrowest, isRail ? bake::LineEnd::Straight : bake::LineEnd::Round)};
            for (std::size_t i = 0; i + 1 < middle.size(); ++i)
            {
                // In a tight bend the inner side turns back, and the round line above covers that place.
                const auto side = [](const Vec3& a, const Vec3& b, const Vec3& c) { return Cross(b - a, c - a).z; };
                const std::array<Vec3, 4> corners{left[i], left[i + 1], right[i + 1], right[i]};
                bool isConvex = true;
                for (std::size_t j = 0; j < 4; ++j)
                {
                    isConvex &= side(corners[j], corners[(j + 1) % 4], corners[(j + 2) % 4]) < 0.0f;
                }
                if (isConvex)
                {
                    parts.push_back(Area::FromCorners(corners));
                }
            }
            return Area::Join(parts);
        }

        // Heights for a sheet: from the ground beside the nearest line of the same sheet.
        class SheetHeights
        {
        public:
            SheetHeights(const PointIndex& points, const SurfaceFinder& ground) : points_(points), ground_(ground)
            {
            }

            // The height between the nearest lines alone.
            float OfLines(const Vec3& place) const
            {
                return Blend(points_.Nearest<3>(place));
            }

            float At(const Vec3& place) const
            {
                constexpr float kReach = 3.0f;
                const auto nearby = points_.Nearest<2>(place);
                const float usual = Blend(nearby);
                const auto hit = ground_.Nearest(place.x, place.y, usual, kReach);
                const float distance = nearby[0].distance;
                return hit ? std::clamp(hit.z, usual - 0.3f - 0.1f * distance, usual + 0.3f + 0.45f * distance) : usual;
            }

        private:
            template <std::size_t Count>
            float Blend(const std::array<PointIndex::Found, Count>& found) const
            {
                float sum = 0.0f;
                float total = 0.0f;
                for (const PointIndex::Found& one : found)
                {
                    const float distance = std::max(one.distance, 0.3f);
                    const float weight = 1.0f / (distance * distance);
                    sum += points_.Points()[one.point].z * weight;
                    total += weight;
                }
                return sum / total;
            }

            const PointIndex& points_;
            const SurfaceFinder& ground_;
        };

        // Turns an area into triangles that follow the ground.
        class AreaMesher
        {
        public:
            struct Settings
            {
                float largest = 64.0f;   // the sides of the squares that the area is cut into, in meters
                float smallest = 8.0f;
                float tolerance = 0.16f; // how far the lines may be from a plane in a square
                float lift = 0.12f;      // above the ground
            };

            AreaMesher(const PointIndex& points, const SurfaceFinder& ground, const Settings& settings, const Workers& workers)
                : points_(points), heights_(points, ground), ground_(ground), settings_(settings), workers_(workers)
            {
            }

            // The areas must not overlap. Where they touch at a line between squares, their triangles fit together.
            std::vector<Shape> Make(const std::vector<Area>& areas) const
            {
                std::vector<Area> cells;
                for (const Area& area : areas)
                {
                    std::ranges::move(Cut(area), std::back_inserter(cells));
                }
                Stitch(cells);

                std::vector<std::vector<Vec3>> triangles(cells.size());
                workers_.ForEach(cells.size(), [&](std::size_t i) { triangles[i] = TrianglesOf(cells[i]); });

                // Shared corners get one height.
                bake::Mesh mesh;
                std::unordered_map<std::uint64_t, std::uint32_t> numbers;
                for (const std::vector<Vec3>& corners : triangles)
                {
                    for (const Vec3& corner : corners)
                    {
                        const auto round = [](float value) { return static_cast<std::uint32_t>(std::lround(value * 1000.0f)); };
                        const std::uint64_t key = static_cast<std::uint64_t>(round(corner.x)) << 32 | round(corner.y);
                        const auto [entry, isNew] = numbers.try_emplace(key, static_cast<std::uint32_t>(mesh.corners.size()));
                        if (isNew)
                        {
                            mesh.corners.push_back(corner);
                        }
                        mesh.indices.push_back(entry->second);
                    }
                }
                constexpr std::size_t kChunk = 256;
                workers_.ForEach((mesh.corners.size() + kChunk - 1) / kChunk, [&](std::size_t chunk)
                {
                    const std::size_t end = std::min(mesh.corners.size(), (chunk + 1) * kChunk);
                    for (std::size_t i = chunk * kChunk; i < end; ++i)
                    {
                        mesh.corners[i].z = heights_.At(mesh.corners[i]) + settings_.lift;
                    }
                });
                LiftOverGround(mesh);

                std::vector<Shape> result;
                result.reserve(mesh.TriangleCount());
                for (std::size_t i = 0; i < mesh.TriangleCount(); ++i)
                {
                    result.push_back(mesh.At(i));
                }
                return result;
            }

        private:
            // Squares in which the ground is almost level. In hills they are smaller.
            std::vector<Area> Cut(const Area& area) const
            {
                if (area.IsEmpty())
                {
                    return {};
                }
                const float start = settings_.largest <= 64.0f ? 512.0f : 1024.0f;
                const Rectangle box = area.Bounds();
                std::vector<Rectangle> squares;
                for (float y = std::floor(box.bottom / start) * start; y < box.top; y += start)
                {
                    for (float x = std::floor(box.left / start) * start; x < box.right; x += start)
                    {
                        squares.push_back({x, y, x + start, y + start});
                    }
                }
                std::vector<std::vector<Area>> parts(squares.size());
                workers_.ForEach(squares.size(),
                                 [&](std::size_t i) { CutSquare(area.Clipped(squares[i]), squares[i], parts[i]); });
                std::vector<Area> cells;
                for (std::vector<Area>& part : parts)
                {
                    std::ranges::move(part, std::back_inserter(cells));
                }
                return cells;
            }

            void CutSquare(const Area& area, const Rectangle& square, std::vector<Area>& cells) const
            {
                if (area.IsEmpty())
                {
                    return;
                }
                const float side = square.right - square.left;
                if (side > settings_.smallest && (side > settings_.largest || !IsLevel(square)))
                {
                    const float half = side / 2.0f;
                    for (const int i : {0, 1, 2, 3})
                    {
                        const float x = square.left + static_cast<float>(i % 2) * half;
                        const float y = square.bottom + static_cast<float>(i / 2) * half;
                        const Rectangle quarter{x, y, x + half, y + half};
                        CutSquare(area.Clipped(quarter), quarter, cells);
                    }
                    return;
                }
                // Cutting leaves edges on top of each other where a hole touches the square. Joining takes them away.
                const Area whole = area.Joined({});
                if (!whole.IsEmpty() && whole.SquareMeters() > 0.02)
                {
                    cells.push_back(whole);
                }
            }

            // Whether a plane fits the lines in and around a square.
            bool IsLevel(const Rectangle& square) const
            {
                const float side = square.right - square.left;
                const Vec3 middle{square.left + side / 2.0f, square.bottom + side / 2.0f, 0.0f};
                std::vector<Vec3> nearby;
                Vec3 mean;
                points_.ForEachWithin(middle, side * 0.75f, [&](std::uint32_t point, float)
                {
                    nearby.push_back(points_.Points()[point]);
                    mean = mean + nearby.back();
                });
                if (nearby.size() <= 3)
                {
                    return true;
                }
                mean = mean * (1.0f / static_cast<float>(nearby.size()));
                double xx = 0.0;
                double xy = 0.0;
                double yy = 0.0;
                double xz = 0.0;
                double yz = 0.0;
                for (Vec3& point : nearby)
                {
                    point = point - mean;
                    xx += point.x * point.x;
                    xy += point.x * point.y;
                    yy += point.y * point.y;
                    xz += point.x * point.z;
                    yz += point.y * point.z;
                }
                // The slopes of the plane with the smallest squared errors. If all points lie on one line, only the slope
                // along the line is known, and the other one stays small.
                const double tiny = 1e-6 * (xx + yy);
                const double determinant = (xx + tiny) * (yy + tiny) - xy * xy;
                const double slopeX = (xz * (yy + tiny) - yz * xy) / determinant;
                const double slopeY = (yz * (xx + tiny) - xz * xy) / determinant;
                return std::ranges::all_of(nearby, [&](const Vec3& point)
                { return std::fabs(slopeX * point.x + slopeY * point.y - point.z) <= settings_.tolerance; });
            }

            // Neighboring squares get the same corners along their common sides. Without that the sides would open where
            // the heights change.
            void Stitch(std::vector<Area>& cells) const
            {
                const std::int64_t step = std::llround(settings_.smallest * 1000.0f);
                using Corners = std::unordered_map<std::int64_t, std::vector<std::int64_t>>;
                std::array<Corners, 2> onLines; // by x and by y
                for (const Area& cell : cells)
                {
                    for (const auto& path : cell.Paths())
                    {
                        for (const auto& point : path)
                        {
                            if (point.x % step == 0)
                            {
                                onLines[0][point.x].push_back(point.y);
                            }
                            if (point.y % step == 0)
                            {
                                onLines[1][point.y].push_back(point.x);
                            }
                        }
                    }
                }
                for (Corners& corners : onLines)
                {
                    for (auto& [line, places] : corners)
                    {
                        std::ranges::sort(places);
                        const auto same = std::ranges::unique(places);
                        places.erase(same.begin(), same.end());
                    }
                }
                workers_.ForEach(cells.size(), [&](std::size_t i)
                {
                    for (auto& path : cells[i].Paths())
                    {
                        std::remove_reference_t<decltype(path)> more;
                        for (std::size_t j = 0; j < path.size(); ++j)
                        {
                            const auto a = path[j];
                            const auto b = path[(j + 1) % path.size()];
                            more.push_back(a);
                            const bool isUpright = a.x == b.x && a.x % step == 0;
                            const bool isLevel = a.y == b.y && a.y % step == 0;
                            if (!isUpright && !isLevel)
                            {
                                continue;
                            }
                            const std::int64_t from = isUpright ? a.y : a.x;
                            const std::int64_t to = isUpright ? b.y : b.x;
                            const std::vector<std::int64_t>& places = isUpright ? onLines[0].at(a.x) : onLines[1].at(a.y);
                            const auto first = std::ranges::upper_bound(places, std::min(from, to));
                            const auto last = std::ranges::lower_bound(places, std::max(from, to));
                            std::vector<std::int64_t> between(first, std::max(first, last));
                            if (from > to)
                            {
                                std::ranges::reverse(between);
                            }
                            for (const std::int64_t place : between)
                            {
                                more.push_back(isUpright ? decltype(a)(a.x, place) : decltype(a)(place, a.y));
                            }
                        }
                        path = std::move(more);
                    }
                });
            }

            // The triangles of a cell. If they can't be found at once, those of its quarters.
            static std::vector<Vec3> TrianglesOf(const Area& cell)
            {
                const auto areaOf = [](const std::vector<Vec3>& corners)
                {
                    double area = 0.0;
                    for (std::size_t i = 0; i < corners.size(); i += 3)
                    {
                        area += std::fabs(Cross(corners[i + 1] - corners[i], corners[i + 2] - corners[i]).z) / 2.0;
                    }
                    return area;
                };
                std::vector<Vec3> triangles = cell.Triangles();
                const double wanted = cell.SquareMeters();
                if (std::fabs(areaOf(triangles) - wanted) < 0.02 + 0.002 * wanted)
                {
                    return triangles;
                }
                const Rectangle box = cell.Bounds();
                constexpr float kTooSmall = 0.5f;
                if (box.right - box.left < kTooSmall && box.top - box.bottom < kTooSmall)
                {
                    return {};
                }
                const float x = (box.left + box.right) / 2.0f;
                const float y = (box.bottom + box.top) / 2.0f;
                triangles.clear();
                for (const Rectangle& quarter : {Rectangle{box.left, box.bottom, x, y}, Rectangle{x, box.bottom, box.right, y},
                                                 Rectangle{box.left, y, x, box.top}, Rectangle{x, y, box.right, box.top}})
                {
                    const std::vector<Vec3> part = TrianglesOf(cell.Clipped(quarter).Joined({}));
                    triangles.insert(triangles.end(), part.begin(), part.end());
                }
                return triangles;
            }

            // Lifts the triangles that the ground sticks through: between two lines at different heights it may have a crest.
            void LiftOverGround(bake::Mesh& mesh) const
            {
                constexpr float kReach = 2.6f;
                constexpr float kAllowed = 0.25f; // meters of ground above a triangle that nobody sees
                constexpr float kMost = 2.7f;
                constexpr int kRounds = 3;
                std::vector<float> start(mesh.corners.size());
                std::ranges::transform(mesh.corners, start.begin(), [](const Vec3& corner) { return corner.z; });
                for (int round = 0; round < kRounds; ++round)
                {
                    std::vector<float> missing(mesh.TriangleCount());
                    constexpr std::size_t kChunk = 256;
                    workers_.ForEach((missing.size() + kChunk - 1) / kChunk, [&](std::size_t chunk)
                    {
                        const std::size_t end = std::min(missing.size(), (chunk + 1) * kChunk);
                        for (std::size_t i = chunk * kChunk; i < end; ++i)
                        {
                            const Shape shape = mesh.At(i);
                            const float longest = std::max({Length(shape[0] - shape[1]), Length(shape[1] - shape[2]),
                                                            Length(shape[2] - shape[0])});
                            const int steps = longest <= 3.0f    ? 0
                                              : longest <= 9.0f  ? 4
                                              : longest <= 18.0f ? 8
                                              : longest <= 36.0f ? 14
                                                                 : 26;
                            for (int a = 0; a <= steps && steps > 0; ++a)
                            {
                                for (int b = 0; a + b <= steps; ++b)
                                {
                                    const float shareA = static_cast<float>(a) / static_cast<float>(steps);
                                    const float shareB = static_cast<float>(b) / static_cast<float>(steps);
                                    const float shareC = 1.0f - shareA - shareB;
                                    const Vec3 place = shape[0] * shareA + shape[1] * shareB + shape[2] * shareC;
                                    if (const auto hit = ground_.Nearest(place.x, place.y, place.z, kReach))
                                    {
                                        missing[i] = std::max(missing[i], hit.z - place.z - kAllowed);
                                    }
                                }
                            }
                        }
                    });
                    std::vector<float> lift(mesh.corners.size());
                    bool isDone = true;
                    for (std::size_t i = 0; i < mesh.indices.size(); ++i)
                    {
                        lift[mesh.indices[i]] = std::max(lift[mesh.indices[i]], missing[i / 3]);
                        isDone &= missing[i / 3] <= 0.0f;
                    }
                    for (std::size_t i = 0; i < mesh.corners.size(); ++i)
                    {
                        mesh.corners[i].z = std::min(mesh.corners[i].z + lift[i], start[i] + kMost);
                    }
                    if (isDone)
                    {
                        break;
                    }
                }
            }

            const PointIndex& points_;
            SheetHeights heights_;
            const SurfaceFinder& ground_;
            Settings settings_;
            const Workers& workers_;
        };

        using SheetKey = std::pair<RoadKind, int>; // kind and level

        // The part of a road that lies on one sheet, as an area.
        struct Piece
        {
            Area area;
            bool isPassage = false; // where a highway goes on, on another sheet; only for its edge
        };

        struct SheetDraft
        {
            std::vector<Piece> pieces;
            std::vector<Vec3> linePoints;
            PointIndex points;
        };

        using SheetDrafts = std::map<SheetKey, SheetDraft>;

        // Puts the lines together into sheets.
        class SheetCollector
        {
        public:
            static SheetDrafts Collect(const std::vector<RoadLine>& lines, const Workers& workers)
            {
                std::vector<std::vector<Work>> works(lines.size());
                workers.ForEach(lines.size(), [&](std::size_t i) { works[i] = AddLine(lines[i]); });
                SheetDrafts drafts;
                for (std::vector<Work>& line : works)
                {
                    for (Work& work : line)
                    {
                        SheetDraft& draft = drafts[work.key];
                        std::ranges::move(work.pieces, std::back_inserter(draft.pieces));
                        draft.linePoints.insert(draft.linePoints.end(), work.points.begin(), work.points.end());
                    }
                }
                for (auto& [key, draft] : drafts)
                {
                    draft.points = PointIndex(std::move(draft.linePoints));
                }
                return drafts;
            }

        private:
            struct Work
            {
                SheetKey key;
                std::vector<Piece> pieces;
                std::vector<Vec3> points;
            };

            static std::vector<Work> AddLine(const RoadLine& line)
            {
                const std::size_t count = line.Size();
                std::vector<int> sheets = line.sheet;
                for (std::size_t i = 0; i < count; ++i)
                {
                    sheets[i] = line.isTunnel[i] != 0 ? -1 : sheets[i];
                }
                const auto before = [](std::size_t place, std::size_t steps) { return place - std::min(place, steps); };
                const auto after = [count](std::size_t place, std::size_t steps) { return std::min(place + steps, count); };

                std::vector<Work> works;
                ForEachRun(sheets, [&](std::size_t first, std::size_t end)
                {
                    if (sheets[first] < 0)
                    {
                        return;
                    }
                    // Stretches overlap a little, except at the mouth of a tunnel, where a road ends straight.
                    const bool fromTunnel = first > 0 && line.isTunnel[first - 1] != 0;
                    const bool intoTunnel = end < count && line.isTunnel[end] != 0;
                    const Stretch stretch{&line, fromTunnel ? first : before(first, 2), intoTunnel ? end : after(end, 2)};
                    if (stretch.end - stretch.first < 2)
                    {
                        return;
                    }
                    Area area = AreaOf(stretch);
                    if (line.kind != RoadKind::Rail)
                    {
                        area = fromTunnel ? CutAtTunnel(area, stretch.Points(), false) : area;
                        area = intoTunnel ? CutAtTunnel(area, stretch.Points(), true) : area;
                    }
                    if (area.IsEmpty())
                    {
                        return;
                    }
                    // The short start of a highway before a tunnel looks like the street that leads there.
                    const bool isStub = line.kind == RoadKind::Highway && end - first < 20 &&
                                        ((first == 0 && intoTunnel) || (end == count && fromTunnel));
                    Work& work = works.emplace_back();
                    work.key = {isStub ? RoadKind::Road : line.kind, sheets[first]};
                    work.pieces.push_back({std::move(area)});
                    work.points.assign(line.points.begin() + static_cast<std::ptrdiff_t>(fromTunnel ? first : before(first, 8)),
                                       line.points.begin() + static_cast<std::ptrdiff_t>(intoTunnel ? end : after(end, 8)));
                    if (line.kind != RoadKind::Highway)
                    {
                        return;
                    }
                    const auto addPassage = [&](std::size_t a, std::size_t b)
                    {
                        if (b - a > 2)
                        {
                            work.pieces.push_back({AreaOf({&line, a, b}), true});
                        }
                    };
                    if (first > 0 && sheets[first - 1] >= 0)
                    {
                        addPassage(before(first, 9), after(first, 2));
                    }
                    if (end < count && sheets[end] >= 0)
                    {
                        addPassage(before(end, 2), after(end, 9));
                    }
                });
                return works;
            }

            static Area CutAtTunnel(const Area& area, std::span<const Vec3> points, bool atEnd)
            {
                constexpr float kReach = 30.0f;
                const std::size_t inner = std::min<std::size_t>(3, points.size() - 1);
                const Vec3& last = atEnd ? points.back() : points.front();
                Vec3 out = last - (atEnd ? points[points.size() - 1 - inner] : points[inner]);
                out.z = 0.0f;
                out = out * (kReach / (Length(out) + 1e-9f));
                const Vec3 across{-out.y, out.x, 0.0f};
                const std::array<Vec3, 4> corners{last + across, last - across, last - across + out, last + across + out};
                return area.Without(Area::FromCorners(corners));
            }
        };

        // Makes the final shapes of all sheets in one square of the map. They influence each other only over short
        // distances, so every square can be made alone, with a margin around it.
        class SquareMaker
        {
        public:
            SquareMaker(const SheetDrafts& drafts, const Rectangle& square, const SurfaceFinder& ground)
                : drafts_(drafts), square_(square), ground_(ground)
            {
            }

            struct Result
            {
                Area area;
                Area edge; // the darker line around a highway
            };

            std::map<SheetKey, Result> Make()
            {
                constexpr float kMargin = 100.0f;
                const Rectangle window{square_.left - kMargin, square_.bottom - kMargin, square_.right + kMargin,
                                       square_.top + kMargin};
                for (const auto& [key, draft] : drafts_)
                {
                    Sheet sheet = MakeSheet(key, draft, window);
                    if (!sheet.area.IsEmpty())
                    {
                        sheets_.emplace(key, std::move(sheet));
                    }
                }
                FillHighways();
                GiveWayToLargerRoads();
                AddTollPlazas();
                CloseHoles();

                std::map<SheetKey, Result> results;
                for (const auto& [key, sheet] : sheets_)
                {
                    Result& result = results[key];
                    result.area = sheet.area.Clipped(square_);
                    if (key.first == RoadKind::Highway)
                    {
                        result.edge = EdgeOf(key, sheet).Clipped(square_);
                    }
                }
                return results;
            }

        private:
            struct Sheet
            {
                Area area;
                Area passages;
                const PointIndex* points;
            };

            // Higher ones take the place of lower ones where they meet at the same height.
            static int Rank(RoadKind kind)
            {
                return kind == RoadKind::Highway ? 2 : kind == RoadKind::Road ? 1 : kind == RoadKind::Dirt ? 0 : -1;
            }

            static Sheet MakeSheet(const SheetKey& key, const SheetDraft& draft, const Rectangle& window)
            {
                std::vector<Area> parts;
                std::vector<Area> passages;
                for (const Piece& piece : draft.pieces)
                {
                    const Rectangle box = piece.area.Bounds();
                    if (box.left < window.right && box.right > window.left && box.bottom < window.top && box.top > window.bottom)
                    {
                        (piece.isPassage ? passages : parts).push_back(piece.area.Clipped(window));
                    }
                }
                Sheet sheet{Area::Join(parts), Area::Join(passages), &draft.points};
                if (key.first == RoadKind::Rail || sheet.area.IsEmpty())
                {
                    return sheet;
                }
                // Close the narrow gaps, take away the thin corners, and make the rest round again.
                constexpr float kThin = 0.6f;
                constexpr float kSmallestPiece = 90.0f;
                const float gap = GapOf(key.first);
                sheet.area = sheet.area.Grown(gap).Grown(-gap - kThin).Grown(kThin).Simplified(0.1f).WithoutSmall(
                    kSmallestPiece, key.first == RoadKind::Highway ? 420.0f : 110.0f);
                return sheet;
            }

            // A spot of an ordinary road inside of a highway is a part of the highway.
            void FillHighways()
            {
                for (auto& [key, sheet] : sheets_)
                {
                    const auto road = sheets_.find({RoadKind::Road, key.second});
                    if (key.first != RoadKind::Highway || road == sheets_.end())
                    {
                        continue;
                    }
                    sheet.area = sheet.area.WithFilledHoles([&](const Area& hole)
                    {
                        const double size = hole.SquareMeters();
                        return size < 3000.0 && hole.Common(road->second.area).SquareMeters() > 0.3 * size;
                    });
                }
            }

            // The part of one area that lies in another one at the same height: there both would be drawn at once.
            Area Overlap(const Area& area, const PointIndex& points, const Sheet& other) const
            {
                constexpr float kLimit = 2.1f; // meters of height
                constexpr float kCell = 6.0f;
                constexpr float kTile = 240.0f;
                const Area common = area.Common(other.area);
                if (common.IsEmpty())
                {
                    return {};
                }
                const SheetHeights heights(points, ground_);
                const SheetHeights otherHeights(*other.points, ground_);
                const Rectangle box = common.Bounds();
                std::vector<Area> parts;
                for (float bottom = std::floor(box.bottom / kTile) * kTile; bottom < box.top; bottom += kTile)
                {
                    for (float left = std::floor(box.left / kTile) * kTile; left < box.right; left += kTile)
                    {
                        const Area part = common.Clipped({left, bottom, left + kTile, bottom + kTile});
                        if (part.IsEmpty())
                        {
                            continue;
                        }
                        const Rectangle bounds = part.Bounds();
                        std::vector<Rectangle> same;
                        bool isAll = true;
                        for (float y = std::floor(bounds.bottom / kCell) * kCell; y < bounds.top; y += kCell)
                        {
                            for (float x = std::floor(bounds.left / kCell) * kCell; x < bounds.right; x += kCell)
                            {
                                const Vec3 middle{x + kCell / 2.0f, y + kCell / 2.0f, 0.0f};
                                if (std::fabs(heights.OfLines(middle) - otherHeights.OfLines(middle)) < kLimit)
                                {
                                    same.push_back({x, y, x + kCell, y + kCell});
                                }
                                else
                                {
                                    isAll = false;
                                }
                            }
                        }
                        parts.push_back(isAll ? part : part.Common(Area::FromRectangles(same)));
                    }
                }
                return Area::Join(parts);
            }

            // Where two shapes meet at the same height, the more important road takes the place, and nobody's edge crosses it.
            void GiveWayToLargerRoads()
            {
                for (auto& [key, sheet] : sheets_)
                {
                    if (key.first != RoadKind::Road && key.first != RoadKind::Dirt)
                    {
                        continue;
                    }
                    for (const auto& [otherKey, other] : sheets_)
                    {
                        if (Rank(otherKey.first) <= Rank(key.first))
                        {
                            continue;
                        }
                        const Area common = Overlap(sheet.area, *sheet.points, other);
                        if (!common.IsEmpty())
                        {
                            constexpr float kSeam = 0.15f; // they overlap by this much, so nothing shines through
                            constexpr float kThin = 0.06f;
                            sheet.area = sheet.area.Without(common.Common(other.area.Grown(-kSeam)))
                                             .Grown(-kThin, bake::Corner::Sharp)
                                             .Grown(kThin, bake::Corner::Sharp)
                                             .Simplified(kThin)
                                             .WithoutSmall(6.0f, 0.0f);
                        }
                    }
                }
            }

            // The lanes of a toll plaza lie between the lanes of the highway and belong to it.
            void AddTollPlazas()
            {
                for (auto& [key, sheet] : sheets_)
                {
                    if (key.first != RoadKind::Highway)
                    {
                        continue;
                    }
                    for (auto& [otherKey, other] : sheets_)
                    {
                        if (otherKey.first != RoadKind::Road)
                        {
                            continue;
                        }
                        const Area beside = sheet.area.Grown(1.2f);
                        if (beside.Common(other.area).IsEmpty())
                        {
                            continue;
                        }
                        for (const Area& piece : other.area.Grown(-2.4f).Grown(2.4f).Pieces())
                        {
                            const double size = piece.SquareMeters();
                            if (size <= 60.0 || size >= 5000.0 || piece.Common(beside).IsEmpty() ||
                                ShareOfEdge(piece, beside) <= 0.62)
                            {
                                continue;
                            }
                            const Vec3 place = piece.PlaceInside();
                            const float higher = SheetHeights(*sheet.points, ground_).OfLines(place) -
                                                 SheetHeights(*other.points, ground_).OfLines(place);
                            if (std::fabs(higher) < 2.0f)
                            {
                                sheet.area = sheet.area.Joined(piece.Grown(0.35f)).Grown(0.6f).Grown(-0.6f);
                                other.area = other.area.Without(piece.Grown(0.2f)).WithoutSmall(12.0f, 0.0f);
                            }
                        }
                    }
                }
            }

            // How much of the outer edge of a piece lies in an area.
            static double ShareOfEdge(const Area& piece, const Area& area)
            {
                // A thin line around the piece, just inside of its edge.
                constexpr float kLine = 0.05f;
                const Area outline = piece.WithoutSmall(0.0f, 1e9f);
                const Area line = outline.Without(outline.Grown(-kLine));
                return line.Common(area).SquareMeters() / std::max(line.SquareMeters(), 1e-6);
            }

            // Closes the small holes between sheets of one height: the ground would look through them.
            void CloseHoles()
            {
                constexpr double kLargest = 130.0;
                constexpr float kSameHeight = 1.6f;
                std::vector<Area> areas;
                std::vector<Sheet*> roads;
                for (auto& [key, sheet] : sheets_)
                {
                    if (key.first == RoadKind::Road || key.first == RoadKind::Highway)
                    {
                        areas.push_back(sheet.area);
                        roads.push_back(&sheet);
                    }
                }
                std::vector<Area> holes;
                Area::Join(areas).WithFilledHoles([&](const Area& hole)
                {
                    if (hole.SquareMeters() <= kLargest)
                    {
                        holes.push_back(hole);
                    }
                    return false;
                });
                for (const Area& hole : holes)
                {
                    const Area around = hole.Grown(0.3f);
                    const Vec3 place = hole.PlaceInside();
                    Sheet* best = nullptr;
                    double most = 0.0;
                    float lowest = std::numeric_limits<float>::max();
                    float highest = std::numeric_limits<float>::lowest();
                    for (Sheet* road : roads)
                    {
                        const double touch = road->area.Clipped(around.Bounds()).Common(around).SquareMeters();
                        if (touch <= 0.0)
                        {
                            continue;
                        }
                        const float height = SheetHeights(*road->points, ground_).OfLines(place);
                        lowest = std::min(lowest, height);
                        highest = std::max(highest, height);
                        if (touch > most)
                        {
                            most = touch;
                            best = road;
                        }
                    }
                    if (best != nullptr && highest - lowest <= kSameHeight)
                    {
                        best->area = best->area.Joined(hole.Grown(0.12f));
                    }
                }
            }

            // The edge leaves out the places where other roads join the highway.
            Area EdgeOf(const SheetKey& key, const Sheet& sheet) const
            {
                constexpr float kWidth = 1.2f;
                Area edge = sheet.area.Grown(kWidth).Without(sheet.area).Without(sheet.passages.Grown(-0.02f));
                std::vector<Area> joined;
                for (const auto& [otherKey, other] : sheets_)
                {
                    if (otherKey != key && Rank(otherKey.first) >= 0)
                    {
                        joined.push_back(Overlap(edge, *sheet.points, other));
                    }
                }
                return edge.Without(Area::Join(joined));
            }

            const SheetDrafts& drafts_;
            Rectangle square_;
            const SurfaceFinder& ground_;
            std::map<SheetKey, Sheet> sheets_;
        };

        std::vector<RoadSheet> MakeSheets(const std::vector<RoadLine>& lines, const SurfaceFinder& ground, const Workers& workers)
        {
            SheetDrafts drafts = SheetCollector::Collect(lines, workers);
            constexpr int kSquare = 512; // meters
            constexpr int kSquares = kMapSide / kSquare;
            std::vector<std::map<SheetKey, SquareMaker::Result>> squares(static_cast<std::size_t>(kSquares) * kSquares);
            workers.ForEach(squares.size(), [&](std::size_t i)
            {
                const float left = kMapStart + static_cast<float>(i % kSquares) * kSquare;
                const float bottom = kMapStart + static_cast<float>(i / kSquares) * kSquare;
                squares[i] = SquareMaker(drafts, {left, bottom, left + kSquare, bottom + kSquare}, ground).Make();
            });

            std::vector<RoadSheet> sheets;
            for (auto& [key, draft] : drafts)
            {
                RoadSheet& sheet = sheets.emplace_back();
                sheet.kind = key.first;
                sheet.level = key.second;
                std::vector<Area> edges;
                for (std::map<SheetKey, SquareMaker::Result>& square : squares)
                {
                    if (const auto result = square.find(key); result != square.end())
                    {
                        sheet.areas.push_back(std::move(result->second.area));
                        edges.push_back(std::move(result->second.edge));
                    }
                }
                AreaMesher::Settings settings;
                sheet.triangles = AreaMesher(draft.points, ground, settings, workers).Make(sheet.areas);
                settings.lift = 0.06f;
                sheet.edge = AreaMesher(draft.points, ground, settings, workers).Make(edges);
                sheet.points = std::move(draft.points);
            }
            return sheets;
        }

        // Wide roads for the view of the whole state. Streets of one lane and short roads are too much there.
        std::vector<Shape> MakeFarRoads(const std::vector<RoadLine>& lines, RoadKind kind, const Area* highways, Area& result,
                                        const SurfaceFinder& ground, const Workers& workers)
        {
            const bool isHighway = kind == RoadKind::Highway;
            const float wider = isHighway ? 5.0f : 1.2f;
            std::vector<Area> parts;
            std::vector<Vec3> points;
            for (const RoadLine& line : lines)
            {
                const auto hidden = std::ranges::count(line.isTunnel, 1);
                const bool isLarge = isHighway || line.lanes >= 2;
                if (line.kind != kind || static_cast<float>(hidden) > 0.9f * static_cast<float>(line.Size()) ||
                    (!isLarge && line.length < 220.0f))
                {
                    continue;
                }
                std::vector<float> widths(line.Size());
                std::ranges::transform(line.left, line.right, widths.begin(), std::plus<>());
                std::ranges::nth_element(widths, widths.begin() + static_cast<std::ptrdiff_t>(widths.size() / 2));
                const float half = std::max(line.width / 2.0f, std::min(widths[widths.size() / 2] / 2.0f, 11.0f)) + wider +
                                   (isLarge && !isHighway ? 1.0f : 0.0f);
                std::vector<Vec3> course;
                for (const std::size_t i : Thinned(line.points, 1.0f, 90.0f))
                {
                    course.push_back(line.points[i]);
                }
                parts.push_back(Area::FromLine(course, half, bake::LineEnd::Round));
                points.insert(points.end(), line.points.begin(), line.points.end());
            }
            const float gap = isHighway ? 6.0f : 3.0f;
            result = Area::Join(parts).Grown(gap).Grown(-gap).Simplified(0.9f);
            const Area area = highways != nullptr ? result.Without(highways->Grown(-1.0f)) : result;
            const PointIndex index(std::move(points));
            AreaMesher::Settings settings;
            settings.largest = 256.0f;
            settings.smallest = 64.0f;
            settings.tolerance = 2.5f;
            settings.lift = 0.6f;
            return AreaMesher(index, ground, settings, workers).Make({area});
        }

        Mask DrawMask(const std::vector<RoadSheet>& sheets)
        {
            Mask mask(kMapSide, kMapSide);
            for (const RoadSheet& sheet : sheets)
            {
                for (const Shape& triangle : sheet.triangles)
                {
                    bake::ForEachSpan(triangle[0], triangle[1], triangle[2], 1.0f, {0, 0, kMapSide, kMapSide},
                                      [&](int y, int first, int last, float, float)
                                      { std::fill(mask.Row(y) + first, mask.Row(y) + last + 1, std::uint8_t{1}); });
                }
            }
            return mask;
        }
    }

    RoadShapes MakeRoadShapes(std::vector<RoadLine>& lines, const SurfaceFinder& ground, const Workers& workers)
    {
        TrimHook(lines);
        SheetFinder(lines).Find();
        NarrowEnds(lines);
        RoadShapes shapes;
        shapes.sheets = MakeSheets(lines, ground, workers);
        Area highways;
        Area roads;
        shapes.farHighways = MakeFarRoads(lines, RoadKind::Highway, nullptr, highways, ground, workers);
        shapes.farRoads = MakeFarRoads(lines, RoadKind::Road, &highways, roads, ground, workers);
        shapes.mask = DrawMask(shapes.sheets);
        return shapes;
    }
}
