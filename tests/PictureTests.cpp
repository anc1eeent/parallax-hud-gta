#include "doctest/doctest.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numeric>
#include <utility>

#include "core/bake/Filters.h"
#include "core/bake/Grid.h"
#include "core/bake/Raster.h"
#include "core/bake/Regions.h"
#include "core/bake/Tiles.h"

using namespace parallax;
using namespace parallax::bake;

namespace
{
    // Something between order and chance, the same on every computer.
    Mask MakePattern(int side, std::uint32_t seed)
    {
        Mask mask(side, side);
        for (std::size_t i = 0; i < mask.Size(); ++i)
        {
            seed = seed * 1664525u + 1013904223u;
            mask.Data()[i] = (seed >> 24) < 9;
        }
        return mask;
    }

    float NearestIn(const Mask& mask, int x, int y)
    {
        float nearest = 1e9f;
        for (int ny = 0; ny < mask.Height(); ++ny)
        {
            for (int nx = 0; nx < mask.Width(); ++nx)
            {
                if (mask.At(nx, ny) != 0)
                {
                    nearest = std::min(nearest, std::hypot(static_cast<float>(nx - x), static_cast<float>(ny - y)));
                }
            }
        }
        return nearest;
    }
}

TEST_CASE("a blur spreads a point and loses nothing")
{
    Grid<float> picture(61, 61);
    picture.At(30, 30) = 100.0f;
    Blur(picture, 2.0f);
    CHECK(std::accumulate(picture.Data(), picture.Data() + picture.Size(), 0.0f) == doctest::Approx(100.0f).epsilon(0.001));
    CHECK(picture.At(30, 30) == doctest::Approx(100.0f / (2.0f * 3.14159f * 4.0f)).epsilon(0.02));
    CHECK(picture.At(33, 30) == doctest::Approx(picture.At(30, 27)));

    // The edges of an even picture stay as they are.
    Grid<float> even(20, 12, 7.0f);
    Blur(even, 3.0f);
    CHECK(even.At(0, 0) == doctest::Approx(7.0f));
    CHECK(even.At(19, 11) == doctest::Approx(7.0f));
}

TEST_CASE("distances and spread values are those of the nearest pixel")
{
    const Mask mask = MakePattern(48, 5);
    const Grid<float> distances = DistanceTo(mask, 1000.0f);
    Grid<float> values(48, 48);
    for (int i = 0; i < 48 * 48; ++i)
    {
        values.Data()[i] = mask.Data()[i] != 0 ? static_cast<float>(i) : -1.0f;
    }
    SpreadValues(values, mask);
    for (int y = 0; y < 48; ++y)
    {
        for (int x = 0; x < 48; ++x)
        {
            const float exact = NearestIn(mask, x, y);
            REQUIRE(distances.At(x, y) == doctest::Approx(exact).epsilon(0.05));
            const int from = static_cast<int>(values.At(x, y));
            REQUIRE(from >= 0);
            REQUIRE(std::hypot(static_cast<float>(from % 48 - x), static_cast<float>(from / 48 - y)) <= exact + 0.75f);
        }
    }
    CHECK(DistanceTo(Mask(4, 4), 50.0f).At(2, 2) == 50.0f);
}

TEST_CASE("masks grow by a disc")
{
    const Mask mask = MakePattern(40, 11);
    for (const float radius : {1.0f, 2.2f, 5.0f, 8.2f})
    {
        const Mask wide = Widened(mask, radius);
        for (int y = 0; y < 40; ++y)
        {
            for (int x = 0; x < 40; ++x)
            {
                REQUIRE((wide.At(x, y) != 0) == (NearestIn(mask, x, y) <= radius));
            }
        }
    }
}

TEST_CASE("opening takes away what is thin, and closing fills narrow gaps")
{
    Mask mask(60, 30);
    for (int y = 0; y < 30; ++y)
    {
        for (int x = 0; x < 60; ++x)
        {
            mask.At(x, y) = x < 25 || x > 27 || y == 15; // two blocks, three columns between them, and a bridge
        }
    }
    CHECK(Opened(mask, 3.0f).At(26, 15) == 0);
    CHECK(Opened(mask, 3.0f).At(10, 15) == 1);
    CHECK(Closed(mask, 3.0f).At(26, 5) == 1);
}

TEST_CASE("the largest and smallest values of a square")
{
    Grid<float> picture(30, 20);
    picture.At(12, 9) = 5.0f;
    picture.At(20, 9) = -3.0f;
    Grid<float> largest = picture;
    SpreadLargest(largest, 3);
    CHECK(largest.At(9, 6) == 5.0f);
    CHECK(largest.At(8, 6) == 0.0f);
    SpreadSmallest(picture, 2);
    CHECK(picture.At(22, 11) == -3.0f);
    CHECK(picture.At(23, 11) == 0.0f);
}

TEST_CASE("shrinking averages, and enlarging goes softly from one value to the next")
{
    Grid<float> picture(8, 8);
    for (int i = 0; i < 64; ++i)
    {
        picture.Data()[i] = static_cast<float>(i % 8);
    }
    const Grid<float> half = Shrink(picture, 2);
    CHECK(half.Width() == 4);
    CHECK(half.At(1, 0) == doctest::Approx(2.5f));
    const Grid<float> large = Enlarge(half, 2, 0, 0, 8, 8);
    CHECK(large.At(3, 4) == doctest::Approx(3.0f));

    // A part of the enlarged picture is the same as that part of the whole.
    const Grid<float> part = Enlarge(half, 2, 2, 4, 4, 4);
    CHECK(part.At(1, 0) == large.At(3, 4));
}

TEST_CASE("regions are pixels that touch each other")
{
    Grid<std::uint8_t> picture(6, 4);
    for (const auto& [x, y] : {std::pair(0, 0), std::pair(1, 0), std::pair(2, 1), std::pair(5, 3)})
    {
        picture.At(x, y) = 7;
    }
    const auto count = [&](bool diagonal)
    {
        const Regions regions(picture, diagonal);
        return std::ranges::count_if(regions.All(), [](const Regions::Region& region) { return region.value == 7; });
    };
    CHECK(count(false) == 3);
    CHECK(count(true) == 2);
    const Regions regions(picture, true);
    std::uint32_t total = 0;
    for (const Regions::Region& region : regions.All())
    {
        total += region.area;
    }
    CHECK(total == 24);
}

TEST_CASE("triangles that share an edge cover every pixel of a square once")
{
    // Twenty triangles around a point, in a square of 64 pixels. No pixel lies exactly on an edge.
    const Window window{3000, 3000, 3064, 3064};
    Grid<int> count(64, 64);
    const Vec3 middle{kMapStart + 3031.37f, kMapStart + 3029.81f, 0.0f};
    constexpr int kCount = 20;
    for (int i = 0; i < kCount; ++i)
    {
        const auto corner = [&](int step)
        {
            const float angle = static_cast<float>(step % kCount) * 2.0f * 3.14159265f / kCount + 0.123f;
            return middle + Vec3{std::cos(angle) * 200.0f, std::sin(angle) * 200.0f, 5.0f};
        };
        ForEachPixel(middle, corner(i), corner(i + 1), 1.0f, window,
                     [&](int x, int y, float z)
                     {
                         ++count.At(x - 3000, y - 3000);
                         CHECK(z >= -0.01f);
                         CHECK(z <= 5.01f);
                     });
    }
    CHECK(std::all_of(count.Data(), count.Data() + count.Size(), [](int value) { return value == 1; }));
}

TEST_CASE("squares of the map cover it once, and parts of a picture come back to their places")
{
    const Workers workers(3);
    Grid<int> count(kMapSide / 64, kMapSide / 64);
    ForEachTile(workers, 768, [&](const Window& window)
    {
        for (int y = window.bottom / 64; y < window.top / 64; ++y)
        {
            for (int x = window.left / 64; x < window.right / 64; ++x)
            {
                ++count.At(x, y);
            }
        }
    });
    CHECK(std::all_of(count.Data(), count.Data() + count.Size(), [](int value) { return value == 1; }));

    Grid<int> picture(16, 16);
    std::iota(picture.Data(), picture.Data() + picture.Size(), 0);
    const Window core{4, 4, 8, 8};
    const Window window = core.Grown(3, 16);
    Grid<int> copy(16, 16);
    Paste(Crop(picture, window), window, core, copy);
    CHECK(copy.At(5, 6) == picture.At(5, 6));
    CHECK(copy.At(3, 6) == 0);
}
