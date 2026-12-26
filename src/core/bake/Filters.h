// Operations on pictures: smaller, larger, softer, and distances in them. All distances are in pixels.

#pragma once

#include <algorithm>

#include "core/bake/Grid.h"

namespace parallax::bake
{
    // Every pixel becomes the average of its neighborhood, weighted with the bell curve of this width.
    void Blur(Grid<float>& picture, float sigma);

    // The average of squares of `factor` x `factor` pixels.
    template <typename T>
    Grid<float> Shrink(const Grid<T>& picture, int factor)
    {
        Grid<float> result(picture.Width() / factor, picture.Height() / factor);
        const float share = 1.0f / static_cast<float>(factor * factor);
        for (int y = 0; y < result.Height(); ++y)
        {
            float* out = result.Row(y);
            for (int i = 0; i < factor; ++i)
            {
                const T* in = picture.Row(y * factor + i);
                for (int x = 0; x < result.Width(); ++x, in += factor)
                {
                    float sum = 0.0f;
                    for (int j = 0; j < factor; ++j)
                    {
                        sum += static_cast<float>(in[j]);
                    }
                    out[x] += sum;
                }
            }
            for (int x = 0; x < result.Width(); ++x)
            {
                out[x] *= share;
            }
        }
        return result;
    }

    // The value between the middles of the pixels, for a place in pixels of this picture.
    template <typename T>
    float Between(const Grid<T>& picture, float x, float y)
    {
        const float right = std::clamp(x - 0.5f, 0.0f, static_cast<float>(picture.Width()) - 1.001f);
        const float up = std::clamp(y - 0.5f, 0.0f, static_cast<float>(picture.Height()) - 1.001f);
        const int left = static_cast<int>(right);
        const int bottom = static_cast<int>(up);
        const float fx = right - static_cast<float>(left);
        const float fy = up - static_cast<float>(bottom);
        const T* row = picture.Row(bottom) + left;
        const T* next = row + picture.Width();
        const float low = static_cast<float>(row[0]) + (static_cast<float>(row[1]) - static_cast<float>(row[0])) * fx;
        const float high = static_cast<float>(next[0]) + (static_cast<float>(next[1]) - static_cast<float>(next[0])) * fx;
        return low + (high - low) * fy;
    }

    // A picture that is larger by `factor`, or a window of it, with soft steps.
    Grid<float> Enlarge(const Grid<float>& picture, int factor, int left, int bottom, int width, int height);

    // How far every pixel is from the nearest one that is not 0. `farthest` if there is none.
    Grid<float> DistanceTo(const Mask& mask, float farthest);

    // Gives every pixel without a value the value of the nearest pixel that has one. Returns how far that one was.
    template <typename T>
    Grid<float> SpreadValues(Grid<T>& picture, const Mask& known);

    // Shapes that are narrower than a disc with this radius disappear; the others keep their size.
    Mask Opened(const Mask& mask, float radius);
    // Gaps that are narrower than the disc are filled.
    Mask Closed(const Mask& mask, float radius);
    // All pixels that are not farther than the radius from the mask.
    Mask Widened(const Mask& mask, float radius);

    // The largest or smallest value in a square of 2 * reach + 1 pixels around each pixel.
    template <typename T>
    void SpreadLargest(Grid<T>& picture, int reach);
    template <typename T>
    void SpreadSmallest(Grid<T>& picture, int reach);
}
