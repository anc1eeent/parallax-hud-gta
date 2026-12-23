// An 8-bit RGBA color, independent of any game's own color type.

#pragma once

#include <cstdint>

namespace parallax::render
{
    struct Color
    {
        std::uint8_t r = 0;
        std::uint8_t g = 0;
        std::uint8_t b = 0;
        std::uint8_t a = 255;

        // A color from a hex value as written in design tools: 0xRRGGBB, fully opaque.
        static constexpr Color FromHex(std::uint32_t rgb)
        {
            return {static_cast<std::uint8_t>(rgb >> 16), static_cast<std::uint8_t>(rgb >> 8),
                    static_cast<std::uint8_t>(rgb), 255};
        }

        // The same color with another alpha, 0 (transparent) to 255 (opaque).
        constexpr Color WithAlpha(std::uint8_t alpha) const
        {
            return {r, g, b, alpha};
        }

        // The same color with its alpha multiplied by `opacity` (0 to 1), for fading whole elements.
        constexpr Color Faded(float opacity) const
        {
            const float clamped = opacity < 0.0f ? 0.0f : (opacity > 1.0f ? 1.0f : opacity);
            return {r, g, b, static_cast<std::uint8_t>(a * clamped + 0.5f)};
        }
    };

    // The color between `a` (t = 0) and `b` (t = 1).
    constexpr Color Mix(Color a, Color b, float t)
    {
        const auto channel = [t](std::uint8_t from, std::uint8_t to)
        { return static_cast<std::uint8_t>(from + (to - from) * t + 0.5f); };
        return {channel(a.r, b.r), channel(a.g, b.g), channel(a.b, b.b), channel(a.a, b.a)};
    }

    namespace colors
    {
        inline constexpr Color kWhite{255, 255, 255, 255};
        inline constexpr Color kBlack{0, 0, 0, 255};
        inline constexpr Color kTransparent{0, 0, 0, 0};
    }
}
