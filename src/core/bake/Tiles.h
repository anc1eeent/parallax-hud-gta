// Works on large pictures of the map square by square. A square usually looks a little beyond its borders, so the squares
// fit together, whatever is done with them.

#pragma once

#include <algorithm>
#include <cstddef>

#include "core/bake/Grid.h"
#include "core/bake/Raster.h"
#include "core/bake/Workers.h"

namespace parallax::bake
{
    // Calls job(window) for all squares of the map with this side, several at once. The side is in the pixels of a
    // picture, and `whole` is the side of that picture.
    template <typename Job>
    void ForEachTile(const Workers& workers, int side, Job&& job, int whole = kMapSide)
    {
        const std::size_t count = static_cast<std::size_t>(whole / side);
        workers.ForEach(count * count, [&](std::size_t i)
        {
            const int x = static_cast<int>(i % count) * side;
            const int y = static_cast<int>(i / count) * side;
            job(Window{x, y, x + side, y + side});
        });
    }

    // The part of a picture inside of a window.
    template <typename T>
    Grid<T> Crop(const Grid<T>& picture, const Window& window)
    {
        Grid<T> result(window.Width(), window.Height());
        for (int y = window.bottom; y < window.top; ++y)
        {
            std::copy(picture.Row(y) + window.left, picture.Row(y) + window.right, result.Row(y - window.bottom));
        }
        return result;
    }

    // Copies `core`, a part of a window, back into the whole picture.
    template <typename T>
    void Paste(const Grid<T>& part, const Window& window, const Window& core, Grid<T>& picture)
    {
        for (int y = core.bottom; y < core.top; ++y)
        {
            const T* row = part.Row(y - window.bottom) + (core.left - window.left);
            std::copy(row, row + core.Width(), picture.Row(y) + core.left);
        }
    }
}
