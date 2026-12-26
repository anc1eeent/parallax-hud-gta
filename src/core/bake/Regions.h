// Finds the connected regions of a picture: pixels of the same value that touch each other.
//
// The regions are kept as rows of pixels and not as another picture, so even the whole map at one meter per pixel
// takes little memory.

#pragma once

#include <cstdint>
#include <vector>

#include "core/bake/Grid.h"

namespace parallax::bake
{
    class Regions
    {
    public:
        // Pixels of one row that lie side by side.
        struct Run
        {
            std::uint16_t row;
            std::uint16_t first;
            std::uint16_t last;
            std::uint32_t region;
        };

        struct Region
        {
            std::uint8_t value;
            std::uint32_t area; // pixels
        };

        // With `diagonal`, pixels that only share a corner touch each other as well.
        Regions(const Grid<std::uint8_t>& picture, bool diagonal);

        const std::vector<Region>& All() const
        {
            return regions_;
        }

        // Sorted by rows, and by columns within a row.
        const std::vector<Run>& Runs() const
        {
            return runs_;
        }

    private:
        std::vector<Region> regions_;
        std::vector<Run> runs_;
    };
}
