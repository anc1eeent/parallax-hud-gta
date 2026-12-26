#include "games/sa/bake/Sea.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <vector>

#include "core/bake/Filters.h"
#include "core/bake/Simplify.h"
#include "core/bake/Tiles.h"
#include "games/sa/bake/Palette.h"
#include "games/sa/bake/ZoneCutter.h"

namespace parallax::sa::baker
{
    namespace
    {
        using bake::ColoredShape;

        // The sea goes on around the map. Everything here is computed for a larger square, in meters.
        constexpr int kAround = 768;
        constexpr int kSide = kMapSide + 2 * kAround;

        // Distances are measured on squares of 3 m, the shapes are drawn on squares of 6 m, and what changes slowly is
        // computed for squares of 12 m.
        constexpr int kFine = 3;
        constexpr int kDrawn = 6;
        constexpr int kCoarse = 12;

        enum Depth : std::uint8_t
        {
            kShallow,
            kMiddle,
            kDeep,
            kDepthCount,
        };

        // A number for each node of a grid, always the same ones: around 0, and mostly between -1 and 1.
        float NodeValue(int x, int y, std::uint32_t seed)
        {
            std::uint32_t hash = static_cast<std::uint32_t>(x) * 73856093u ^ static_cast<std::uint32_t>(y) * 19349663u ^
                                 seed * 83492791u;
            float sum = 0.0f;
            constexpr int kTerms = 4; // the sum of a few random numbers follows the bell curve
            for (int i = 0; i < kTerms; ++i)
            {
                hash ^= hash >> 16;
                hash *= 0x7FEB352Du;
                hash ^= hash >> 15;
                hash *= 0x846CA68Bu;
                hash ^= hash >> 16;
                sum += static_cast<float>(hash & 0xFFFF) / 65535.0f - 0.5f;
            }
            return sum * 1.7320508f;
        }

        // Smooth random hills with this distance between them, in meters.
        float Noise(float x, float y, float distance, std::uint32_t seed)
        {
            const float column = std::floor(x / distance);
            const float row = std::floor(y / distance);
            const auto weights = [](float t)
            {
                return std::array<float, 4>{((-0.5f * t + 1.0f) * t - 0.5f) * t, (1.5f * t - 2.5f) * t * t + 1.0f,
                                            ((-1.5f * t + 2.0f) * t + 0.5f) * t, (0.5f * t - 0.5f) * t * t};
            };
            const std::array<float, 4> across = weights(x / distance - column);
            const std::array<float, 4> up = weights(y / distance - row);
            float sum = 0.0f;
            for (int i = 0; i < 4; ++i)
            {
                for (int j = 0; j < 4; ++j)
                {
                    sum += up[i] * across[j] * NodeValue(static_cast<int>(column) + j - 1, static_cast<int>(row) + i - 1, seed);
                }
            }
            return sum;
        }

        // The shares of the land around the map are 0.
        Grid<float> WithSea(const Grid<float>& picture, int cell)
        {
            const int margin = kAround / cell;
            Grid<float> result(kSide / cell, kSide / cell);
            for (int y = 0; y < picture.Height(); ++y)
            {
                std::copy_n(picture.Row(y), picture.Width(), result.Row(y + margin) + margin);
            }
            return result;
        }

        // Where the three shapes are.
        class Depths
        {
        public:
            Depths(const Ground& ground, const WaterMap& water, const ZoneMap& zones, const Workers& workers)
            {
                Grid<float> land(kMapSide / kFine, kMapSide / kFine);
                Grid<float> sand(kMapSide / kCoarse, kMapSide / kCoarse);
                Grid<float> town(kMapSide / kCoarse, kMapSide / kCoarse);
                Grid<float> dry(kMapSide / kCoarse, kMapSide / kCoarse);
                bake::ForEachTile(workers, kTile, [&](const Window& window)
                {
                    MeasureShares(zones, window, land, dry, sand, town);
                });
                land = WithSea(land, kFine);
                dry = WithSea(dry, kCoarse);
                sand = WithSea(sand, kCoarse);
                town = WithSea(town, kCoarse);

                Mask isLand(land.Width(), land.Height());
                Mask isWater(land.Width(), land.Height());
                for (std::size_t i = 0; i < land.Size(); ++i)
                {
                    isLand.Data()[i] = land.Data()[i] > 0.5f;
                    isWater.Data()[i] = land.Data()[i] <= 0.5f;
                }
                land = {};
                Grid<float> toLand;
                Grid<float> toWater;
                workers.ForEach(3, [&](std::size_t i)
                {
                    if (i == 0)
                    {
                        toLand = bake::DistanceTo(isLand, kFarAway / kFine);
                        for (std::size_t j = 0; j < toLand.Size(); ++j)
                        {
                            toLand.Data()[j] *= kFine;
                        }
                    }
                    else if (i == 1)
                    {
                        toWater = bake::DistanceTo(isWater, kFarAway / kFine);
                    }
                    else
                    {
                        FindSea(ground, water);
                    }
                });

                distance_ = bake::Shrink(toLand, kDrawn / kFine);
                shown_ = bake::Shrink(toWater, kDrawn / kFine);
                for (std::size_t i = 0; i < shown_.Size(); ++i)
                {
                    // The shapes go on for a little under the land, so there is no gap at the coast.
                    constexpr float kUnderLand = 10.0f;
                    shown_.Data()[i] = std::clamp(127.0f + (kUnderLand - shown_.Data()[i] * kFine) * 12.0f, 0.0f, 254.0f);
                }
                FindBorders(toLand, dry, sand, town, workers);
            }

            // For the cutter. The window is in meters of the map.
            ZoneFields FieldsIn(const Window& window) const
            {
                const Window pixels = PixelsOf(window);
                ZoneFields fields{pixels, kDrawn, Grid<std::uint8_t>(pixels.Width(), pixels.Height()), {}};
                for (std::size_t depth = 0; depth < kDepthCount; ++depth)
                {
                    fields.strengths[depth] = Grid<std::uint8_t>(pixels.Width(), pixels.Height());
                }
                for (int y = 0; y < pixels.Height(); ++y)
                {
                    for (int x = 0; x < pixels.Width(); ++x)
                    {
                        const float shallow = ValueAt(shallow_, pixels, x, y);
                        const float notDeep = ValueAt(notDeep_, pixels, x, y);
                        const std::array<float, kDepthCount> shares{shallow, std::min(1.0f - shallow, notDeep),
                                                                    std::min(1.0f - shallow, 1.0f - notDeep)};
                        for (std::size_t depth = 0; depth < kDepthCount; ++depth)
                        {
                            fields.strengths[depth].At(x, y) = static_cast<std::uint8_t>(std::lround(shares[depth] * 254.0f));
                        }
                        fields.zones.At(x, y) =
                            static_cast<std::uint8_t>(std::ranges::max_element(shares) - shares.begin());
                    }
                }
                return fields;
            }

            // Above 127 where the sea is drawn.
            Grid<std::uint8_t> ShownIn(const Window& window) const
            {
                const Window pixels = PixelsOf(window);
                Grid<std::uint8_t> result(pixels.Width(), pixels.Height());
                for (int y = 0; y < pixels.Height(); ++y)
                {
                    for (int x = 0; x < pixels.Width(); ++x)
                    {
                        result.At(x, y) = static_cast<std::uint8_t>(ValueAt(shown_, pixels, x, y) + 0.5f);
                    }
                }
                return result;
            }

            // Whether the game has the sea here, and not a lake or a dry pit.
            bool IsSea(const Vec3& place) const
            {
                return isSea_.Near(PixelOf(place.x + kAround, kFine), PixelOf(place.y + kAround, kFine)) != 0;
            }

            // How far the land is, in meters.
            float DistanceAt(const Vec3& place) const
            {
                const auto toPixel = [](float value) { return (value - kMapStart + kAround) / kDrawn; };
                return bake::Between(distance_, toPixel(place.x), toPixel(place.y));
            }

        private:
            static constexpr int kTile = 768;
            static constexpr float kFarAway = 1e5f; // meters

            static Window PixelsOf(const Window& window)
            {
                return {window.left / kDrawn, window.bottom / kDrawn, window.right / kDrawn, window.top / kDrawn};
            }

            // Pictures here begin at the corner of the larger square, windows at that of the map.
            static float ValueAt(const Grid<float>& picture, const Window& pixels, int x, int y)
            {
                constexpr int kMargin = kAround / kDrawn;
                return picture.Near(pixels.left + x + kMargin, pixels.bottom + y + kMargin);
            }

            static void MeasureShares(const ZoneMap& zones, const Window& window, Grid<float>& land, Grid<float>& dry,
                                      Grid<float>& sand, Grid<float>& town)
            {
                constexpr std::uint8_t kShore = 127;
                const Grid<std::uint8_t> coast = zones.LandIn(window);
                for (int y = window.bottom; y < window.top; ++y)
                {
                    const std::uint8_t* row = coast.Row(y - window.bottom);
                    const std::uint8_t* labels = zones.Labels().Row(y) + window.left;
                    for (int x = 0; x < window.Width(); ++x)
                    {
                        if (row[x] > kShore)
                        {
                            const int column = window.left + x;
                            land.At(column / kFine, y / kFine) += 1.0f / (kFine * kFine);
                            dry.At(column / kCoarse, y / kCoarse) += 1.0f;
                            sand.At(column / kCoarse, y / kCoarse) += static_cast<Zone>(labels[x]) == Zone::Sand ? 1.0f : 0.0f;
                        }
                    }
                }
                for (int y = window.bottom / kCoarse; y < window.top / kCoarse; ++y)
                {
                    for (int x = window.left / kCoarse; x < window.right / kCoarse; ++x)
                    {
                        const float middleX = kMapStart + (static_cast<float>(x) + 0.5f) * kCoarse;
                        const float middleY = kMapStart + (static_cast<float>(y) + 0.5f) * kCoarse;
                        town.At(x, y) = zones.TownAt(middleX, middleY) * dry.At(x, y);
                    }
                }
            }

            void FindSea(const Ground& ground, const WaterMap& water)
            {
                constexpr float kLevel = 0.05f; // water above it is no sea
                constexpr float kReach = 34.0f; // meters: also a little under the land
                constexpr float kPit = -0.4f;
                constexpr int kPixels = kMapSide / kFine;
                constexpr int kMargin = kAround / kFine;
                Grid<float> level = water.Draw({0, 0, kPixels, kPixels}, kFine);
                Mask known(kPixels, kPixels);
                Mask isPit(kPixels, kPixels);
                for (int y = 0; y < kPixels; ++y)
                {
                    for (int x = 0; x < kPixels; ++x)
                    {
                        const int middleX = x * kFine + kFine / 2;
                        const int middleY = y * kFine + kFine / 2;
                        known.At(x, y) = level.At(x, y) != kNoWater;
                        isPit.At(x, y) = known.At(x, y) == 0 && ground.land.At(middleX, middleY) != 0 &&
                                         ground.HeightAt(middleX, middleY) < kPit;
                    }
                }
                const Grid<float> distance = bake::SpreadValues(level, known);
                isSea_ = Mask(kSide / kFine, kSide / kFine, 1);
                constexpr int kEdge = 25; // the sea of the game ends a little before the map does
                for (int y = kEdge; y < kPixels - kEdge; ++y)
                {
                    for (int x = kEdge; x < kPixels - kEdge; ++x)
                    {
                        isSea_.At(x + kMargin, y + kMargin) = distance.At(x, y) * kFine < kReach &&
                                                              std::fabs(level.At(x, y)) < kLevel && isPit.At(x, y) == 0;
                    }
                }
            }

            // How far the borders between the shapes are from the coast changes from place to place.
            void FindBorders(const Grid<float>& toLand, Grid<float>& dry, Grid<float>& sand, Grid<float>& town,
                             const Workers& workers)
            {
                constexpr float kSoft = 3.5f; // squares of 12 m
                Grid<float> width = HalfWidths(toLand);
                Grid<float>* const smoothed[] = {&dry, &sand, &town};
                workers.ForEach(std::size(smoothed), [&](std::size_t i) { bake::Blur(*smoothed[i], kSoft); });

                Grid<float> toMiddle(dry.Width(), dry.Height());
                Grid<float> toDeep(dry.Width(), dry.Height());
                workers.ForEach(static_cast<std::size_t>(dry.Height()), [&](std::size_t row)
                {
                    const int y = static_cast<int>(row);
                    for (int x = 0; x < dry.Width(); ++x)
                    {
                        const float eastward = (static_cast<float>(x) + 0.5f) * kCoarse;
                        const float northward = (static_cast<float>(y) + 0.5f) * kCoarse;
                        const float land = dry.At(x, y) + 0.15f;
                        const float beach = std::clamp(sand.At(x, y) / land * 1.6f, 0.0f, 1.0f);
                        const float quay = std::clamp(town.At(x, y) / land * 1.3f, 0.0f, 1.0f);
                        const float wave =
                            Noise(eastward, northward, 179.0f, 1) * 0.7f + Noise(eastward, northward, 104.0f, 2) * 0.3f;
                        const float longWave =
                            Noise(eastward, northward, 320.0f, 3) * 0.75f + Noise(eastward, northward, 171.0f, 4) * 0.25f;
                        // A river keeps a line of deeper water in its middle.
                        const float half = width.At(x, y);
                        const float shallow = (20.0f + 46.0f * beach) * (1.0f + 0.45f * std::clamp(wave, -1.2f, 1.6f)) *
                                                  (1.0f - 0.55f * quay) +
                                              4.0f;
                        toMiddle.At(x, y) = std::min(shallow, 0.33f * half + 1.2f);
                        toDeep.At(x, y) = (92.0f + 40.0f * beach) * (1.0f + 0.38f * std::clamp(longWave, -1.2f, 1.6f)) *
                                              (1.0f - 0.25f * quay) +
                                          10.0f + std::max(0.0f, 125.0f - half) * 3.0f;
                    }
                });

                workers.ForEach(2, [&](std::size_t i)
                {
                    // Over how many meters a border is spread; only its middle counts.
                    const float spread = i == 0 ? 40.0f : 60.0f;
                    const float softness = i == 0 ? 1.7f : 2.4f; // pixels
                    Grid<float>& picture = i == 0 ? shallow_ : notDeep_;
                    picture = distance_;
                    bake::Blur(picture, softness);
                    const Grid<float> border = bake::Enlarge(i == 0 ? toMiddle : toDeep, kCoarse / kDrawn, 0, 0, picture.Width(),
                                                             picture.Height());
                    for (std::size_t j = 0; j < picture.Size(); ++j)
                    {
                        picture.Data()[j] = std::clamp(0.5f - (picture.Data()[j] - border.Data()[j]) / spread, 0.0f, 1.0f);
                    }
                });
            }

            // Half the width of the water at each place, for squares of 12 m.
            static Grid<float> HalfWidths(const Grid<float>& toLand)
            {
                constexpr int kFactor = kCoarse / kFine;
                Grid<float> width(toLand.Width() / kFactor, toLand.Height() / kFactor);
                for (int y = 0; y < toLand.Height(); ++y)
                {
                    const float* in = toLand.Row(y);
                    float* out = width.Row(y / kFactor);
                    for (int x = 0; x < toLand.Width(); ++x)
                    {
                        out[x / kFactor] = std::max(out[x / kFactor], in[x]);
                    }
                }
                for (const int reach : {2, 3, 5})
                {
                    Grid<float> widest = width;
                    bake::SpreadLargest(widest, reach);
                    const float most = static_cast<float>(reach * kCoarse) * 0.8f; // wide water keeps its own numbers
                    for (std::size_t i = 0; i < width.Size(); ++i)
                    {
                        width.Data()[i] = width.Data()[i] > most ? width.Data()[i] : widest.Data()[i];
                    }
                }
                bake::Blur(width, 2.25f);
                return width;
            }

            Grid<float> distance_; // meters to the land, for squares of 6 m like the next ones
            Grid<float> shown_;
            Grid<float> shallow_; // above 0.5 in the shallow water
            Grid<float> notDeep_; // above 0.5 in the shallow and in the middle water
            Mask isSea_;          // for squares of 3 m
        };

        std::uint32_t ColorAt(const Depths& depths, std::uint8_t depth, const Vec3& place)
        {
            constexpr Color kColors[] = {palette::kShallow, palette::kMiddle, palette::kDeep};
            // Far from the land the deep water gets a little darker.
            const float far = depth == kDeep ? std::clamp((depths.DistanceAt(place) - 150.0f) / 500.0f, 0.0f, 1.0f) : 0.0f;
            return PackColor(Mix(kColors[depth], palette::kAbyss, far));
        }

        std::vector<ColoredShape> MakeTile(const Depths& depths, const Window& core)
        {
            constexpr int kSquare = 96; // meters
            constexpr CutPrecision kPrecision{kSquare, 24.0f, 24.0f, 4.0f, 0.35f};
            constexpr int kMargin = (ZoneCutter::MarginFor(kPrecision.longest) / kDrawn + 1) * kDrawn;
            constexpr float kError = 0.5f;
            const Window window{core.left - kMargin, core.bottom - kMargin, core.right + kMargin, core.top + kMargin};
            const ZoneCutter cutter(depths.FieldsIn(window), depths.ShownIn(window), {}, kPrecision, core);
            ZonedTriangles pieces;
            for (int y = core.bottom; y < core.top; y += kSquare)
            {
                for (int x = core.left; x < core.right; x += kSquare)
                {
                    const auto corner = [&](int dx, int dy)
                    {
                        return Vec3{kMapStart + static_cast<float>(x + dx * kSquare),
                                    kMapStart + static_cast<float>(y + dy * kSquare), 0.0f};
                    };
                    cutter.Cut({corner(0, 0), corner(1, 0), corner(1, 1)}, pieces);
                    cutter.Cut({corner(0, 0), corner(1, 1), corner(0, 1)}, pieces);
                }
            }
            bake::Welder welder;
            for (std::size_t i = 0; i < pieces.shapes.size(); ++i)
            {
                const auto& [a, b, c] = pieces.shapes[i];
                if (pieces.zones[i] != kUnderWater && depths.IsSea((a + b + c) * (1.0f / 3.0f)))
                {
                    welder.Add(pieces.shapes[i], pieces.zones[i]);
                }
            }
            const std::vector<std::uint8_t> kinds = welder.Kinds();
            bake::Mesh mesh = welder.Take();
            std::vector<std::uint8_t> locked;
            const auto isOnEdge = [](float value, int low, int high)
            {
                const float place = value - kMapStart;
                return place <= static_cast<float>(low) || place >= static_cast<float>(high);
            };
            for (const Vec3& corner : mesh.corners)
            {
                locked.push_back(isOnEdge(corner.x, core.left, core.right) || isOnEdge(corner.y, core.bottom, core.top));
            }
            bake::Simplify(mesh, kError, locked);

            std::vector<ColoredShape> result;
            for (std::size_t i = 0; i < mesh.TriangleCount(); ++i)
            {
                const Shape shape = mesh.At(i);
                const std::uint8_t depth = kinds[mesh.indices[3 * i]];
                result.push_back({shape, {ColorAt(depths, depth, shape[0]), ColorAt(depths, depth, shape[1]),
                                          ColorAt(depths, depth, shape[2])}});
            }
            return result;
        }

        // The open sea, far around the map.
        std::vector<ColoredShape> MakeOpenSea()
        {
            constexpr float kEdge = 12000.0f;
            constexpr float kInner = kSide / 2.0f;
            constexpr float kSquare = 1500.0f;
            const std::uint32_t color = PackColor(palette::kAbyss);
            std::vector<ColoredShape> result;
            const auto add = [&](float left, float bottom, float right, float top)
            {
                const int columns = static_cast<int>(std::ceil((right - left) / kSquare));
                const int rows = static_cast<int>(std::ceil((top - bottom) / kSquare));
                for (int y = 0; y < rows; ++y)
                {
                    for (int x = 0; x < columns; ++x)
                    {
                        const auto corner = [&](int dx, int dy)
                        {
                            return Vec3{std::lerp(left, right, static_cast<float>(x + dx) / static_cast<float>(columns)),
                                        std::lerp(bottom, top, static_cast<float>(y + dy) / static_cast<float>(rows)), 0.0f};
                        };
                        result.push_back({{corner(0, 0), corner(1, 0), corner(1, 1)}, {color, color, color}});
                        result.push_back({{corner(0, 0), corner(1, 1), corner(0, 1)}, {color, color, color}});
                    }
                }
            };
            add(-kEdge, -kEdge, -kInner, kEdge);
            add(kInner, -kEdge, kEdge, kEdge);
            add(-kInner, -kEdge, kInner, -kInner);
            add(-kInner, kInner, kInner, kEdge);
            return result;
        }
    }

    void AddSea(const Ground& ground, const WaterMap& water, const ZoneMap& zones, const Workers& workers,
                bake::SceneBuilder& scene)
    {
        constexpr int kTile = 384;
        constexpr int kTiles = kSide / kTile;
        const Depths depths(ground, water, zones, workers);
        std::vector<std::vector<ColoredShape>> results(static_cast<std::size_t>(kTiles) * kTiles);
        workers.ForEach(results.size(), [&](std::size_t i)
        {
            const int x = static_cast<int>(i % kTiles) * kTile - kAround;
            const int y = static_cast<int>(i / kTiles) * kTile - kAround;
            results[i] = MakeTile(depths, {x, y, x + kTile, y + kTile});
        });
        results.push_back(MakeOpenSea());
        for (const std::vector<ColoredShape>& result : results)
        {
            scene.Add(map::Detail::Simple, map::Layer::Sea, result);
        }
        scene.Pack(workers);
    }
}
