// Pictures of numbers: heights, colors or kinds of ground on a square grid.

#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace parallax::bake
{
    template <typename T>
    class Grid
    {
    public:
        Grid() = default;

        Grid(int width, int height, T value = T{})
            : width_(width), height_(height), values_(static_cast<std::size_t>(width) * height, value)
        {
        }

        int Width() const
        {
            return width_;
        }

        int Height() const
        {
            return height_;
        }

        bool Empty() const
        {
            return values_.empty();
        }

        std::size_t Size() const
        {
            return values_.size();
        }

        T* Row(int y)
        {
            return values_.data() + static_cast<std::ptrdiff_t>(y) * width_;
        }

        const T* Row(int y) const
        {
            return values_.data() + static_cast<std::ptrdiff_t>(y) * width_;
        }

        T& At(int x, int y)
        {
            return Row(y)[x];
        }

        const T& At(int x, int y) const
        {
            return Row(y)[x];
        }

        // The value at a place, or at the edge of the picture if the place lies outside.
        const T& Near(int x, int y) const
        {
            return Row(std::clamp(y, 0, height_ - 1))[std::clamp(x, 0, width_ - 1)];
        }

        T* Data()
        {
            return values_.data();
        }

        const T* Data() const
        {
            return values_.data();
        }

        void Fill(T value)
        {
            std::fill(values_.begin(), values_.end(), value);
        }

    private:
        int width_ = 0;
        int height_ = 0;
        std::vector<T> values_;
    };

    using Mask = Grid<std::uint8_t>; // 0 or 1
}
