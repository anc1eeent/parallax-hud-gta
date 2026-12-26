// The textures of the game (.txd). The map doesn't show them, but their colors tell what a surface is, and the holes in
// some of them are the pattern of fences and bridges.

#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "core/files/Bytes.h"

namespace parallax::files
{
    struct TextureSummary
    {
        std::string name;
        float red = 0.0f; // the average color, 0 to 255
        float green = 0.0f;
        float blue = 0.0f;
        float opacity = 1.0f; // the average, 0 for glass that isn't there and 1 for a wall
    };

    // The opacity of every point of a texture, 0 to 255.
    struct OpacityPicture
    {
        std::string name;
        std::uint32_t width = 0;
        std::uint32_t height = 0;
        std::vector<std::uint8_t> values; // empty for a texture without holes
    };

    // Throw FileError if the file is damaged. A texture in a format that the game doesn't use on the PC is left out.
    std::vector<TextureSummary> SummarizeTextures(Bytes data);
    std::vector<OpacityPicture> ReadOpacity(Bytes data);
}
