#include "core/map/Outline.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <map>
#include <utility>

namespace parallax::map
{
    namespace
    {
        // A corner of the grid between the coordinates.
        using Corner = std::pair<int, int>;

        void Sort(std::vector<float>& values)
        {
            std::ranges::sort(values);
            const auto rest = std::ranges::unique(values);
            values.erase(rest.begin(), rest.end());
        }

        // Without the corners where the line goes straight on.
        std::vector<GroundPoint> Straighten(const std::vector<GroundPoint>& line)
        {
            std::vector<GroundPoint> result;
            const std::size_t count = line.size();
            for (std::size_t i = 0; i < count; ++i)
            {
                const GroundPoint& before = line[(i + count - 1) % count];
                const GroundPoint& here = line[i];
                const GroundPoint& after = line[(i + 1) % count];
                const bool straight = (before.x == here.x && here.x == after.x) || (before.y == here.y && here.y == after.y);
                if (!straight)
                {
                    result.push_back(here);
                }
            }
            return result;
        }

        std::vector<GroundPoint> CutCorners(const std::vector<GroundPoint>& line, float cut)
        {
            constexpr float kMost = 0.35f; // of a side, so that something is left of it
            std::vector<GroundPoint> result;
            const std::size_t count = line.size();
            for (std::size_t i = 0; i < count; ++i)
            {
                const GroundPoint& here = line[i];
                for (const GroundPoint& other : {line[(i + count - 1) % count], line[(i + 1) % count]})
                {
                    const float length = std::hypot(other.x - here.x, other.y - here.y);
                    const float part = std::min(cut / length, kMost);
                    result.push_back({std::lerp(here.x, other.x, part), std::lerp(here.y, other.y, part)});
                }
            }
            return result;
        }
    }

    std::vector<std::vector<GroundPoint>> TraceBorders(std::vector<float> xs, std::vector<float> ys,
                                                       const std::function<bool(float x, float y)>& inside, float cut)
    {
        Sort(xs);
        Sort(ys);
        const int columns = static_cast<int>(xs.size()) - 1;
        const int rows = static_cast<int>(ys.size()) - 1;
        if (columns < 1 || rows < 1)
        {
            return {};
        }
        std::vector<char> filled(static_cast<std::size_t>(columns) * rows, 0);
        for (int y = 0; y < rows; ++y)
        {
            for (int x = 0; x < columns; ++x)
            {
                filled[static_cast<std::size_t>(y) * columns + x] =
                    inside((xs[x] + xs[x + 1]) * 0.5f, (ys[y] + ys[y + 1]) * 0.5f) ? 1 : 0;
            }
        }
        const auto isFilled = [&](int x, int y)
        { return x >= 0 && y >= 0 && x < columns && y < rows && filled[static_cast<std::size_t>(y) * columns + x] != 0; };

        // The sides between a filled cell and an empty one, with the filled cell on the left.
        std::multimap<Corner, Corner> sides;
        for (int y = 0; y < rows; ++y)
        {
            for (int x = 0; x < columns; ++x)
            {
                if (!isFilled(x, y))
                {
                    continue;
                }
                if (!isFilled(x, y - 1))
                {
                    sides.emplace(Corner{x, y}, Corner{x + 1, y});
                }
                if (!isFilled(x + 1, y))
                {
                    sides.emplace(Corner{x + 1, y}, Corner{x + 1, y + 1});
                }
                if (!isFilled(x, y + 1))
                {
                    sides.emplace(Corner{x + 1, y + 1}, Corner{x, y + 1});
                }
                if (!isFilled(x - 1, y))
                {
                    sides.emplace(Corner{x, y + 1}, Corner{x, y});
                }
            }
        }

        // Side after side until the line is closed. Where two pieces touch at a corner, a left turn stays with the
        // same piece.
        std::vector<std::vector<GroundPoint>> borders;
        while (!sides.empty())
        {
            std::vector<GroundPoint> line;
            const Corner start = sides.begin()->first;
            Corner from = start;
            Corner way{0, 0};
            do
            {
                const auto [first, last] = sides.equal_range(from);
                auto next = first;
                for (auto side = first; side != last; ++side)
                {
                    const Corner turn{side->second.first - from.first, side->second.second - from.second};
                    if (way.first * turn.second - way.second * turn.first > 0)
                    {
                        next = side;
                    }
                }
                if (next == last)
                {
                    break;
                }
                line.push_back({xs[from.first], ys[from.second]});
                way = {next->second.first - from.first, next->second.second - from.second};
                from = next->second;
                sides.erase(next);
            } while (from != start);
            borders.push_back(CutCorners(Straighten(line), cut));
        }
        return borders;
    }

    std::vector<Vector> LayOnGround(const std::vector<GroundPoint>& line, bool closed, const HeightGrid& ground)
    {
        constexpr float kStep = 24.0f;
        std::vector<Vector> result;
        const std::size_t count = line.size();
        const std::size_t sides = closed ? count : count - std::min<std::size_t>(count, 1);
        for (std::size_t i = 0; i < sides; ++i)
        {
            const GroundPoint& from = line[i];
            const GroundPoint& to = line[(i + 1) % count];
            const int steps = std::max(1, static_cast<int>(std::ceil(std::hypot(to.x - from.x, to.y - from.y) / kStep)));
            for (int step = 0; step < steps; ++step)
            {
                const float part = static_cast<float>(step) / static_cast<float>(steps);
                const float x = std::lerp(from.x, to.x, part);
                const float y = std::lerp(from.y, to.y, part);
                result.push_back({x, y, ground.At(x, y)});
            }
        }
        if (!closed && count > 0)
        {
            result.push_back({line.back().x, line.back().y, ground.At(line.back().x, line.back().y)});
        }
        return result;
    }
}
