#include "core/render/Pixels.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace parallax::render
{
    namespace
    {
        constexpr int kChannels = 4;
        constexpr int kBoxCount = 3;

        // The average of every pixel and its `radius` neighbors on both sides, along one line of the
        // picture. The sum moves along with the pixel (one enters, one leaves), so the time doesn't depend
        // on the radius. `step` is the distance between neighbors in bytes: a pixel for rows, a whole row
        // for columns.
        void BoxBlurLine(const std::uint8_t* source, std::uint8_t* target, int count, std::ptrdiff_t step, int radius)
        {
            const int size = radius * 2 + 1;
            for (int channel = 0; channel < kChannels; ++channel)
            {
                const auto at = [=](int i) -> int { return source[std::clamp(i, 0, count - 1) * step + channel]; };
                int sum = 0;
                for (int i = -radius; i <= radius; ++i)
                {
                    sum += at(i);
                }
                for (int i = 0; i < count; ++i)
                {
                    target[i * step + channel] = static_cast<std::uint8_t>((sum + size / 2) / size);
                    sum += at(i + radius + 1) - at(i - radius);
                }
            }
        }

        // The radii of three box blurs that together come closest to a Gaussian blur of this strength. Box
        // blurs in a row add up their variances, and one of size n has the variance (n^2 - 1) / 12.
        std::array<int, kBoxCount> BoxRadii(float sigma)
        {
            const float variance = 12.0f * sigma * sigma;
            const float idealSize = std::sqrt(variance / kBoxCount + 1.0f);
            const int smallRadius = std::max(0, static_cast<int>((idealSize - 1.0f) * 0.5f));
            const float smallSize = static_cast<float>(smallRadius * 2 + 1);
            // With m small boxes and the rest one step larger, the variances add up to the wanted one.
            const float m = (variance - kBoxCount * (smallSize * smallSize + 4.0f * smallSize + 3.0f)) / (-4.0f * smallSize - 4.0f);
            const int smallCount = std::clamp(static_cast<int>(std::lround(m)), 0, kBoxCount);

            std::array<int, kBoxCount> radii{};
            for (int i = 0; i < kBoxCount; ++i)
            {
                radii[i] = i < smallCount ? smallRadius : smallRadius + 1;
            }
            return radii;
        }

        bool IsEmpty(const Pixels& pixels)
        {
            return pixels.width <= 0 || pixels.height <= 0 ||
                   pixels.rgba.size() < static_cast<std::size_t>(pixels.width) * pixels.height * kChannels;
        }
    }

    void CopyScaled(const Pixels& source, const PixelArea& from, Pixels& target, const PixelArea& to)
    {
        const float stepX = static_cast<float>(from.width) / static_cast<float>(to.width);
        const float stepY = static_cast<float>(from.height) / static_cast<float>(to.height);
        for (int y = 0; y < to.height; ++y)
        {
            const float top = y * stepY;
            const float bottom = std::min(top + stepY, static_cast<float>(from.height));
            for (int x = 0; x < to.width; ++x)
            {
                const float left = x * stepX;
                const float right = std::min(left + stepX, static_cast<float>(from.width));
                // A pixel counts by how much of it is covered. Its color also counts by its opacity, so what is
                // transparent doesn't change the color of its neighbors.
                float covered = 0.0f;
                float opacity = 0.0f;
                std::array<float, 3> color{};
                std::array<float, 3> hidden{}; // the same without the opacity, for fully transparent pixels
                for (int sy = static_cast<int>(top); sy < static_cast<int>(std::ceil(bottom)); ++sy)
                {
                    const float height = std::min(bottom, sy + 1.0f) - std::max(top, static_cast<float>(sy));
                    const std::uint8_t* pixel = source.rgba.data() +
                                                (static_cast<std::size_t>(from.y + sy) * source.width + from.x +
                                                 static_cast<int>(left)) * kChannels;
                    for (int sx = static_cast<int>(left); sx < static_cast<int>(std::ceil(right)); ++sx, pixel += kChannels)
                    {
                        const float part = height * (std::min(right, sx + 1.0f) - std::max(left, static_cast<float>(sx)));
                        covered += part;
                        opacity += part * pixel[3];
                        for (int i = 0; i < 3; ++i)
                        {
                            color[i] += part * pixel[3] * pixel[i];
                            hidden[i] += part * pixel[i];
                        }
                    }
                }
                std::uint8_t* result = target.rgba.data() +
                                       (static_cast<std::size_t>(to.y + y) * target.width + to.x + x) * kChannels;
                for (int i = 0; i < 3; ++i)
                {
                    result[i] = static_cast<std::uint8_t>((opacity > 0.0f ? color[i] / opacity : hidden[i] / covered) + 0.5f);
                }
                result[3] = static_cast<std::uint8_t>(opacity / covered + 0.5f);
            }
        }
    }

    void Blur(Pixels& pixels, float sigma)
    {
        if (IsEmpty(pixels) || sigma <= 0.0f)
        {
            return;
        }

        const std::ptrdiff_t stride = static_cast<std::ptrdiff_t>(pixels.width) * kChannels;
        std::vector<std::uint8_t> other(pixels.rgba.size());
        for (const int radius : BoxRadii(sigma))
        {
            if (radius == 0)
            {
                continue;
            }
            // Blurring rows and then columns gives the same result as blurring in all directions at once.
            for (int y = 0; y < pixels.height; ++y)
            {
                BoxBlurLine(pixels.rgba.data() + y * stride, other.data() + y * stride, pixels.width, kChannels, radius);
            }
            for (int x = 0; x < pixels.width; ++x)
            {
                BoxBlurLine(other.data() + x * kChannels, pixels.rgba.data() + x * kChannels, pixels.height, stride,
                            radius);
            }
        }
    }

    void AddColorFringes(Pixels& pixels, float amount)
    {
        if (IsEmpty(pixels) || amount <= 0.0f)
        {
            return;
        }

        const std::vector<std::uint8_t> source = pixels.rgba;
        const float centerX = (pixels.width - 1) * 0.5f;
        const float centerY = (pixels.height - 1) * 0.5f;

        // One channel of the source between four pixels, blended by how close each one is.
        const auto sample = [&](float x, float y, int channel)
        {
            x = std::clamp(x, 0.0f, static_cast<float>(pixels.width - 1));
            y = std::clamp(y, 0.0f, static_cast<float>(pixels.height - 1));
            const int left = static_cast<int>(x);
            const int top = static_cast<int>(y);
            const int right = std::min(left + 1, pixels.width - 1);
            const int bottom = std::min(top + 1, pixels.height - 1);
            const float fx = x - left;
            const float fy = y - top;
            const auto at = [&](int px, int py)
            { return static_cast<float>(source[(static_cast<std::size_t>(py) * pixels.width + px) * kChannels + channel]); };
            const float upper = at(left, top) + (at(right, top) - at(left, top)) * fx;
            const float lower = at(left, bottom) + (at(right, bottom) - at(left, bottom)) * fx;
            return static_cast<std::uint8_t>(upper + (lower - upper) * fy + 0.5f);
        };

        // To make a channel larger, each pixel takes its value from a point closer to the center.
        const float redScale = 1.0f / (1.0f + amount);
        const float blueScale = 1.0f + amount;
        for (int y = 0; y < pixels.height; ++y)
        {
            for (int x = 0; x < pixels.width; ++x)
            {
                std::uint8_t* pixel = pixels.rgba.data() + (static_cast<std::size_t>(y) * pixels.width + x) * kChannels;
                const float dx = x - centerX;
                const float dy = y - centerY;
                pixel[0] = sample(centerX + dx * redScale, centerY + dy * redScale, 0);
                pixel[2] = sample(centerX + dx * blueScale, centerY + dy * blueScale, 2);
            }
        }
    }
}
