// What a game adds to the map while it is open: lines on the ground, such as a route or a border, and colors over
// whole areas, such as fog.
//
// Both become a part of the map's picture, so a map that stands still shows them without drawing them again.

#pragma once

#include <cstdint>
#include <vector>

#include "core/map/Camera.h"

namespace parallax::map
{
    // A line with the same width everywhere on the screen. Behind buildings it is faint.
    struct Line
    {
        std::vector<Vector> points;
        bool closed = false;     // it ends where it began
        std::uint32_t color = 0; // 0xAARRGGBB
        float width = 3.0f;      // for a screen with 1080 rows of pixels; larger screens get a wider line
        float glow = 0.0f;       // how far a soft light reaches beyond the line, on each side
        float fadeIn = 0.0f;     // it appears over so many meters from its first point; one of its points should be there
    };

    // The cover lies over a square with this side, in meters, centered on the middle of the map. That is more than the
    // land, so the sea around it has a cover too.
    inline constexpr float kCoverSide = 8192.0f;

    // A picture over the whole map, seen from above. Its first row is in the south, and beyond the square its edges go
    // on.
    struct Cover
    {
        int side = 0; // in pixels; 0 if there is none
        std::vector<std::uint32_t> pixels; // 0xAARRGGBB, the colors multiplied by the opacity
    };

    struct Overlay
    {
        std::vector<Line> lines;
        Cover cover;
        // Whoever changes the lines or the cover counts these up. The map is drawn again then.
        std::uint32_t linesVersion = 0;
        std::uint32_t coverVersion = 0;
    };
}
