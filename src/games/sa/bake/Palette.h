// The colors of the map: pale towns, one green, yellow sand, white streets, cream highways, light blue houses and three
// blues for the water.

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace parallax::sa::baker
{
    // Red, green and blue, 0 to 255.
    struct Color
    {
        float red = 0.0f;
        float green = 0.0f;
        float blue = 0.0f;

        friend constexpr Color operator*(const Color& color, float factor)
        {
            return {color.red * factor, color.green * factor, color.blue * factor};
        }

        friend constexpr Color operator+(const Color& a, const Color& b)
        {
            return {a.red + b.red, a.green + b.green, a.blue + b.blue};
        }
    };

    // From the usual notation, such as 0xF3F2F9.
    constexpr Color Hex(std::uint32_t value)
    {
        return {static_cast<float>((value >> 16) & 255), static_cast<float>((value >> 8) & 255), static_cast<float>(value & 255)};
    }

    constexpr Color Mix(const Color& a, const Color& b, float share)
    {
        return a * (1.0f - share) + b * share;
    }

    // As the video card wants it: 0xAARRGGBB.
    inline std::uint32_t PackColor(const Color& color, std::uint32_t opacity = 255)
    {
        const auto channel = [](float value)
        { return static_cast<std::uint32_t>(std::nearbyint(std::clamp(value, 0.0f, 255.0f))); };
        return opacity << 24 | channel(color.red) << 16 | channel(color.green) << 8 | channel(color.blue);
    }

    // A house, a bridge or a wall: from the side and from above.
    struct Paint
    {
        Color wall;
        Color top;
    };

    namespace palette
    {
        inline constexpr Color kShallow = Hex(0x78CDEE);
        inline constexpr Color kMiddle = Hex(0x56B8DF);
        inline constexpr Color kDeep = Hex(0x3F9FC8);
        inline constexpr Color kAbyss = Hex(0x3893BB); // far from the land

        // The land, in the order of Zone.
        inline constexpr Color kZones[] = {
            Hex(0xC8CAD5), // city
            Hex(0xD6D8E1), // lot
            Hex(0xB4B5BF), // yard
            Hex(0x93C49B), // green
            Hex(0x8ABD93), // forest
            Hex(0xC9CD9A), // dry
            Hex(0xEAD4A6), // desert
            Hex(0xF7E7BB), // sand
            Hex(0xDFCBA4), // earth
            Hex(0xC2B9AD), // rock
            Hex(0xD8AE8E), // red rock
            Hex(0xDFD692), // field
        };

        inline constexpr Color kLake = Hex(0x62BFE4);
        inline constexpr Color kDeck = Hex(0xC8CAD5);
        inline constexpr Color kRoad = Hex(0xF3F2F9);
        inline constexpr Color kLane = Hex(0xC6C8D6);
        inline constexpr Color kHighway = Hex(0xFBF0CD);
        inline constexpr Color kHighwayEdge = Hex(0xE6CD8B);
        inline constexpr Color kStripe = Hex(0xECD18A);
        inline constexpr Color kDirtRoad = Hex(0xE8D6AB);
        inline constexpr Color kDirtRoadOnSand = Hex(0xD3B680);
        inline constexpr Color kRail = Hex(0x8D8C96);
        inline constexpr Color kSleepers = Hex(0xCFD0D9);

        inline constexpr Paint kHouse{Hex(0x8EA3CB), Hex(0xBCCBE8)};
        inline constexpr Paint kHouseWithDoor{Hex(0x7592CF), Hex(0x9CB7EC)};
        inline constexpr Paint kConcrete{Hex(0xA6ABBA), Hex(0xCFD2DC)};
        inline constexpr Paint kSteel{Hex(0x94A1B8), Hex(0xB7C1D3)};
        inline constexpr Paint kBars{Hex(0x8393AE), Hex(0xB3BFD4)};
        inline constexpr Paint kWood{Hex(0xAB8D6B), Hex(0xCFB08A)};

        // The countryside has red, orange and cream roofs, and gray ones on sheds and factories.
        inline constexpr Paint kRural[] = {{Hex(0xA8605A), Hex(0xD07A70)},
                                           {Hex(0xB98A6C), Hex(0xE0AE88)},
                                           {Hex(0xC4BFB4), Hex(0xF0EBDD)},
                                           {Hex(0x8B8EA3), Hex(0xB4B6C6)}};
        inline constexpr Paint kRuralWithDoor{Hex(0x9C4640), Hex(0xC4584F)};
    }
}
