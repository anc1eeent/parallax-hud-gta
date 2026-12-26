#include "core/bake/Filters.h"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <vector>

namespace parallax::bake
{
    namespace
    {
        // The lengths of the steps to the neighbors of a pixel, chosen so that sums of them are close to real distances.
        constexpr float kStraight = 1.0f;
        constexpr float kDiagonal = 1.4f;
        constexpr float kKnight = 2.1969f; // two to the side and one up, like in chess

        // Mirrors a place outside of a row back into it, so the edges of a picture don't get darker when it is blurred.
        int Mirror(int i, int count)
        {
            if (count == 1)
            {
                return 0;
            }
            const int period = 2 * (count - 1);
            i = ((i % period) + period) % period;
            return i < count ? i : period - i;
        }

        // Lets distances grow over a picture, down and then up again. Whoever gets its distance from a neighbor also takes
        // the value of the neighbor, if there are values.
        template <typename T>
        void GrowDistances(Grid<float>& distance, T* values)
        {
            const int width = distance.Width();
            const int height = distance.Height();
            // Two pixels of margin on each side of the rows, so no step leads out of them.
            constexpr int kMargin = 2;
            constexpr float kOutside = 1e12f;
            std::vector<float> rows[3];
            for (std::vector<float>& row : rows)
            {
                row.assign(static_cast<std::size_t>(width) + 2 * kMargin, kOutside);
            }
            for (const int direction : {1, -1})
            {
                for (std::vector<float>& row : rows)
                {
                    std::ranges::fill(row, kOutside);
                }
                for (int i = 0; i < height; ++i)
                {
                    const int y = direction > 0 ? i : height - 1 - i;
                    float* line = distance.Row(y);
                    float* now = rows[i % 3].data() + kMargin;
                    const float* last = rows[(i + 2) % 3].data() + kMargin;
                    const float* before = rows[(i + 1) % 3].data() + kMargin;
                    if (values == nullptr)
                    {
                        for (int x = 0; x < width; ++x)
                        {
                            float best = std::min(line[x], last[x] + kStraight);
                            best = std::min(best, std::min(last[x - 1], last[x + 1]) + kDiagonal);
                            best = std::min(best, std::min(last[x - 2], last[x + 2]) + kKnight);
                            now[x] = std::min(best, std::min(before[x - 1], before[x + 1]) + kKnight);
                        }
                        for (int step = 1, x = direction > 0 ? 0 : width - 1; step <= width; ++step, x += direction)
                        {
                            now[x] = std::min(now[x], now[x - direction] + kStraight);
                        }
                    }
                    else
                    {
                        const std::ptrdiff_t up = -direction * static_cast<std::ptrdiff_t>(width);
                        T* value = values + static_cast<std::ptrdiff_t>(y) * width;
                        for (int step = 1, x = direction > 0 ? 0 : width - 1; step <= width; ++step, x += direction)
                        {
                            float best = line[x];
                            if (best > 0.0f)
                            {
                                std::ptrdiff_t from = 0;
                                const auto look = [&](float candidate, std::ptrdiff_t offset)
                                {
                                    if (candidate < best)
                                    {
                                        best = candidate;
                                        from = offset;
                                    }
                                };
                                look(now[x - direction] + kStraight, -direction);
                                look(last[x] + kStraight, up);
                                look(last[x - 1] + kDiagonal, up - 1);
                                look(last[x + 1] + kDiagonal, up + 1);
                                look(last[x - 2] + kKnight, up - 2);
                                look(last[x + 2] + kKnight, up + 2);
                                look(before[x - 1] + kKnight, 2 * up - 1);
                                look(before[x + 1] + kKnight, 2 * up + 1);
                                if (from != 0)
                                {
                                    value[x] = value[x + from];
                                }
                            }
                            now[x] = best;
                        }
                    }
                    std::copy(now, now + width, line);
                }
            }
        }

        // 0 where the mask has the value `start`, and `farthest` elsewhere.
        Grid<float> StartDistances(const Mask& mask, bool start, float farthest)
        {
            Grid<float> distance(mask.Width(), mask.Height());
            float* out = distance.Data();
            const std::uint8_t* in = mask.Data();
            for (std::size_t i = 0; i < mask.Size(); ++i)
            {
                out[i] = (in[i] != 0) == start ? 0.0f : farthest;
            }
            return distance;
        }

        // For each pixel: whether one with `wanted` is not farther than the radius. A disc is a stack of rows, so first
        // every row spreads to the sides, as far as each row of the disc reaches, and then the rows join.
        Mask Reached(const Mask& mask, std::uint8_t wanted, float radius)
        {
            const int width = mask.Width();
            const int height = mask.Height();
            const int reach = static_cast<int>(radius);
            Mask result(width, height);
            Mask spread(width, height);
            std::vector<std::uint8_t> line(static_cast<std::size_t>(width) + 2 * reach);
            for (int row = 0; row <= reach;)
            {
                const auto reachOf = [radius](int y)
                { return static_cast<int>(std::sqrt(radius * radius - static_cast<float>(y * y))); };
                const int side = reachOf(row);
                const int window = 2 * side + 1;
                for (int y = 0; y < height; ++y)
                {
                    // Windows of 2, 4, 8... pixels are made from two halves.
                    std::uint8_t* values = line.data();
                    const std::uint8_t* in = mask.Row(y);
                    std::fill_n(values, side, std::uint8_t{0});
                    for (int x = 0; x < width; ++x)
                    {
                        values[side + x] = in[x] == wanted;
                    }
                    std::fill_n(values + side + width, side, std::uint8_t{0});
                    int size = 1;
                    for (; 2 * size <= window; size *= 2)
                    {
                        for (int x = 0; x < width + 2 * side - size; ++x)
                        {
                            values[x] |= values[x + size];
                        }
                    }
                    std::uint8_t* out = spread.Row(y);
                    const std::uint8_t* others = values + window - size;
                    for (int x = 0; x < width; ++x)
                    {
                        out[x] = values[x] | others[x];
                    }
                }
                // All rows of the disc with the same length.
                for (; row <= reach && reachOf(row) == side; ++row)
                {
                    for (int y = 0; y < height; ++y)
                    {
                        std::uint8_t* out = result.Row(y);
                        for (const int other : {y - row, y + row})
                        {
                            if (other >= 0 && other < height)
                            {
                                const std::uint8_t* in = spread.Row(other);
                                for (int x = 0; x < width; ++x)
                                {
                                    out[x] |= in[x];
                                }
                            }
                        }
                    }
                }
            }
            return result;
        }

        // The pixels that are farther than the radius from everything that is not in the mask.
        Mask Narrowed(const Mask& mask, float radius)
        {
            Mask result = Reached(mask, 0, radius);
            for (std::size_t i = 0; i < result.Size(); ++i)
            {
                result.Data()[i] ^= 1;
            }
            return result;
        }

        // The best value of every window of 2 * reach + 1 values. Windows of 2, 4, 8... values are made from two halves.
        template <typename T, typename Better>
        void SpreadBest(Grid<T>& picture, int reach, Better better)
        {
            const int width = picture.Width();
            const int height = picture.Height();
            const int window = 2 * reach + 1;
            const auto best = [better](T a, T b) { return better(a, b) ? a : b; };

            std::vector<T> line(static_cast<std::size_t>(width) + 2 * reach);
            for (int y = 0; y < height; ++y)
            {
                T* row = picture.Row(y);
                std::fill_n(line.data(), reach, row[0]);
                std::copy(row, row + width, line.data() + reach);
                std::fill_n(line.data() + reach + width, reach, row[width - 1]);
                T* values = line.data();
                int size = 1;
                for (; 2 * size <= window; size *= 2)
                {
                    for (int x = 0; x < width + 2 * reach - size; ++x)
                    {
                        values[x] = best(values[x], values[x + size]);
                    }
                }
                for (int x = 0; x < width; ++x)
                {
                    row[x] = best(values[x], values[x + window - size]);
                }
            }

            Grid<T> rows(width, height + 2 * reach);
            for (int y = 0; y < rows.Height(); ++y)
            {
                const T* row = picture.Row(std::clamp(y - reach, 0, height - 1));
                std::copy(row, row + width, rows.Row(y));
            }
            int size = 1;
            for (; 2 * size <= window; size *= 2)
            {
                for (int y = 0; y < rows.Height() - size; ++y)
                {
                    T* values = rows.Row(y);
                    const T* others = rows.Row(y + size);
                    for (int x = 0; x < width; ++x)
                    {
                        values[x] = best(values[x], others[x]);
                    }
                }
            }
            for (int y = 0; y < height; ++y)
            {
                const T* first = rows.Row(y);
                const T* second = rows.Row(y + window - size);
                T* row = picture.Row(y);
                for (int x = 0; x < width; ++x)
                {
                    row[x] = best(first[x], second[x]);
                }
            }
        }
    }

    void Blur(Grid<float>& picture, float sigma)
    {
        const int reach = std::max(1, static_cast<int>(std::lround(sigma * 4.0f)));
        std::vector<float> weights(static_cast<std::size_t>(reach) + 1);
        float total = 0.0f;
        for (int i = 0; i <= reach; ++i)
        {
            weights[i] = std::exp(-0.5f * static_cast<float>(i * i) / (sigma * sigma));
            total += i == 0 ? weights[i] : 2.0f * weights[i];
        }
        for (float& weight : weights)
        {
            weight /= total;
        }

        const int width = picture.Width();
        const int height = picture.Height();
        Grid<float> across(width, height);
        std::vector<float> padded(static_cast<std::size_t>(width) + 2 * reach);
        for (int y = 0; y < height; ++y)
        {
            const float* in = picture.Row(y);
            std::copy(in, in + width, padded.data() + reach);
            for (int i = 1; i <= reach; ++i)
            {
                padded[reach - i] = in[Mirror(-i, width)];
                padded[reach + width - 1 + i] = in[Mirror(width - 1 + i, width)];
            }
            const float* middle = padded.data() + reach;
            float* out = across.Row(y);
            for (int x = 0; x < width; ++x)
            {
                out[x] = middle[x] * weights[0];
            }
            for (int i = 1; i <= reach; ++i)
            {
                const float weight = weights[i];
                for (int x = 0; x < width; ++x)
                {
                    out[x] += (middle[x - i] + middle[x + i]) * weight;
                }
            }
        }
        for (int y = 0; y < height; ++y)
        {
            float* out = picture.Row(y);
            const float* same = across.Row(y);
            for (int x = 0; x < width; ++x)
            {
                out[x] = same[x] * weights[0];
            }
            for (int i = 1; i <= reach; ++i)
            {
                const float weight = weights[i];
                const float* below = across.Row(Mirror(y - i, height));
                const float* above = across.Row(Mirror(y + i, height));
                for (int x = 0; x < width; ++x)
                {
                    out[x] += (below[x] + above[x]) * weight;
                }
            }
        }
    }

    Grid<float> Enlarge(const Grid<float>& picture, int factor, int left, int bottom, int width, int height)
    {
        // The two pixels that a column lies between, and how close it is to the second.
        struct Column
        {
            int first;
            float share;
        };
        const float scale = 1.0f / static_cast<float>(factor);
        const auto place = [scale](int at, int count) -> Column
        {
            const float position = std::clamp((static_cast<float>(at) + 0.5f) * scale - 0.5f, 0.0f, count - 1.001f);
            const int first = static_cast<int>(position);
            return {first, position - static_cast<float>(first)};
        };
        std::vector<Column> columns(width);
        for (int x = 0; x < width; ++x)
        {
            columns[x] = place(left + x, picture.Width());
        }
        Grid<float> result(width, height);
        for (int y = 0; y < height; ++y)
        {
            const auto [first, share] = place(bottom + y, picture.Height());
            const float* low = picture.Row(first);
            const float* high = picture.Row(first + 1);
            float* out = result.Row(y);
            for (int x = 0; x < width; ++x)
            {
                const auto& [column, across] = columns[x];
                const float a = low[column] + (low[column + 1] - low[column]) * across;
                const float b = high[column] + (high[column + 1] - high[column]) * across;
                out[x] = a + (b - a) * share;
            }
        }
        return result;
    }

    Grid<float> DistanceTo(const Mask& mask, float farthest)
    {
        Grid<float> distance = StartDistances(mask, true, farthest);
        GrowDistances<float>(distance, nullptr);
        return distance;
    }

    template <typename T>
    Grid<float> SpreadValues(Grid<T>& picture, const Mask& known)
    {
        constexpr float kUnknown = 1e9f;
        Grid<float> distance = StartDistances(known, true, kUnknown);
        GrowDistances(distance, picture.Data());
        return distance;
    }

    template Grid<float> SpreadValues(Grid<float>&, const Mask&);
    template Grid<float> SpreadValues(Grid<std::uint8_t>&, const Mask&);

    Mask Widened(const Mask& mask, float radius)
    {
        return Reached(mask, 1, radius);
    }

    Mask Opened(const Mask& mask, float radius)
    {
        return Widened(Narrowed(mask, radius), radius);
    }

    Mask Closed(const Mask& mask, float radius)
    {
        return Narrowed(Widened(mask, radius), radius);
    }

    template <typename T>
    void SpreadLargest(Grid<T>& picture, int reach)
    {
        SpreadBest(picture, reach, std::greater<T>());
    }

    template <typename T>
    void SpreadSmallest(Grid<T>& picture, int reach)
    {
        SpreadBest(picture, reach, std::less<T>());
    }

    template void SpreadLargest(Grid<float>&, int);
    template void SpreadLargest(Grid<std::uint8_t>&, int);
    template void SpreadSmallest(Grid<float>&, int);
    template void SpreadSmallest(Grid<std::uint8_t>&, int);
}
