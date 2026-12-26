// A picture in memory, and the effects the mod applies to one before it becomes a texture.
//
// Meant for small pictures: everything here runs on the CPU, once per picture. A picture that fills
// the screen is worked on at a fraction of its size and stretched when it is drawn.

#pragma once

#include <cstdint>
#include <vector>

namespace parallax::render
{
    struct Pixels
    {
        int width = 0;
        int height = 0;
        std::vector<std::uint8_t> rgba; // 4 bytes per pixel, top row first
    };

    // A part of a picture, in pixels.
    struct PixelArea
    {
        int x = 0;
        int y = 0;
        int width = 0;
        int height = 0;
    };

    // Copies a part of one picture into a part of another, at another size: every pixel becomes the average of
    // those it covers. For making something smaller; what gets larger stays blocky.
    void CopyScaled(const Pixels& source, const PixelArea& from, Pixels& target, const PixelArea& to);

    // Gaussian blur; `sigma` is its strength in pixels. The edges of the picture are extended outwards,
    // so they don't darken.
    void Blur(Pixels& pixels, float sigma);

    // The color fringes of a cheap lens: red grows away from the picture's center and blue shrinks towards
    // it, by `amount` of the distance to the center (0.005 is half a percent).
    void AddColorFringes(Pixels& pixels, float amount);
}
