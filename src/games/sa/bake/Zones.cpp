#include "games/sa/bake/Zones.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "core/Log.h"
#include "core/bake/Filters.h"
#include "core/bake/Pattern.h"
#include "core/bake/Regions.h"
#include "core/bake/Tiles.h"
#include "core/files/Model.h"
#include "games/sa/bake/FaceIndex.h"

namespace parallax::sa::baker
{
    namespace
    {
        constexpr int kTile = 512; // the squares that the map is worked on in, in meters
        constexpr int kTiles = kMapSide / kTile;

        using bake::Crop;
        using bake::ForEachTile;
        using bake::Paste;

        // Labels: a Zone, or this.
        constexpr std::uint8_t kNone = 255;

        // Large shapes are found on coarse grids: squares of 8 and of 4 meters.
        constexpr int kCoarse = 8;
        constexpr int kMedium = 4;

        constexpr std::uint8_t Label(Zone zone)
        {
            return static_cast<std::uint8_t>(zone);
        }

        bool IsNatural(std::uint8_t label)
        {
            return label >= Label(Zone::Green) && label <= Label(Zone::Field);
        }

        // The share of each square of `side` meters where test(x, y) is true, softened.
        template <typename Test>
        Grid<float> ShareOf(const Workers& workers, int side, float softness, Test&& test)
        {
            Grid<float> shares(kMapSide / side, kMapSide / side);
            workers.ForEach(static_cast<std::size_t>(shares.Height()), [&](std::size_t row)
            {
                float* out = shares.Row(static_cast<int>(row));
                for (int y = static_cast<int>(row) * side; y < (static_cast<int>(row) + 1) * side; ++y)
                {
                    for (int x = 0; x < kMapSide; ++x)
                    {
                        out[x / side] += test(x, y) ? 1.0f : 0.0f;
                    }
                }
                for (int x = 0; x < shares.Width(); ++x)
                {
                    out[x] /= static_cast<float>(side * side);
                }
            });
            bake::Blur(shares, softness);
            return shares;
        }

        Grid<float> EnlargedIn(const Grid<float>& coarse, int side, const Window& window)
        {
            return bake::Enlarge(coarse, side, window.left, window.bottom, window.Width(), window.Height());
        }

        // Fills the places without a label with the nearest one.
        void Spread(Grid<std::uint8_t>& labels, const Workers& workers)
        {
            constexpr int kMargin = 64;
            const Grid<std::uint8_t> before = labels;
            const auto fill = [&](const Window& core)
            {
                const Window window = core.Grown(kMargin, labels.Width());
                Grid<std::uint8_t> part = Crop(before, window);
                Mask known(part.Width(), part.Height());
                bool hasGaps = false;
                bool hasLabels = false;
                for (std::size_t i = 0; i < part.Size(); ++i)
                {
                    known.Data()[i] = part.Data()[i] != kNone;
                    hasGaps |= part.Data()[i] == kNone;
                    hasLabels |= part.Data()[i] != kNone;
                }
                if (!hasGaps)
                {
                    return;
                }
                if (!hasLabels)
                {
                    part.Fill(Label(Zone::Sand)); // far out at sea
                }
                bake::SpreadValues(part, known);
                Paste(part, window, core, labels);
            };
            ForEachTile(workers, kTile, fill, labels.Width());
        }

        // How large a zone has to be to stay, in square meters.
        using Sizes = std::array<float, kZoneCount>;

        // Takes away the regions that are too small to be a shape of their own; what lies around closes over them. With
        // `town`, regions in a town may be smaller.
        void LeaveOutSmall(Grid<std::uint8_t>& labels, const Sizes& sizes, const Grid<float>* town)
        {
            const bake::Regions regions(labels, false);
            std::vector<float> townShare(regions.All().size());
            if (town != nullptr)
            {
                for (const bake::Regions::Run& run : regions.Runs())
                {
                    // The town changes slowly, so a few places are enough for a row.
                    const int middle = (run.first + run.last) / 2;
                    const float share = town->At(middle / kCoarse, run.row / kCoarse);
                    townShare[run.region] += share * static_cast<float>(run.last - run.first + 1);
                }
            }
            for (const bake::Regions::Run& run : regions.Runs())
            {
                const auto& [value, area] = regions.All()[run.region];
                if (value == kNone)
                {
                    continue;
                }
                constexpr float kInTown = 70.0f;
                const float share = townShare[run.region] / static_cast<float>(area);
                const float least = std::lerp(sizes[value], std::min(sizes[value], kInTown), share);
                if (static_cast<float>(area) < least)
                {
                    std::fill(labels.Row(run.row) + run.first, labels.Row(run.row) + run.last + 1, kNone);
                }
            }
        }

        // Strips narrower than a line of the map are no shapes: the verge between a street and its pavement, a bank
        // beside a road.
        void LeaveOutThin(Grid<std::uint8_t>& labels, const Grid<float>& town, const Workers& workers)
        {
            constexpr int kMargin = 24;
            constexpr float kStreets = 0.45f;
            const Grid<std::uint8_t> before = labels;
            ForEachTile(workers, kTile, [&](const Window& core)
            {
                const Window window = core.Grown(kMargin, kMapSide);
                const Grid<std::uint8_t> part = Crop(before, window);
                const Grid<float> streets = EnlargedIn(town, kCoarse, window);
                Grid<std::uint8_t> result = part;
                std::array<bool, 256> isPresent{};
                for (std::size_t i = 0; i < part.Size(); ++i)
                {
                    isPresent[part.Data()[i]] = true;
                }
                for (std::uint8_t label = 0; label < kZoneCount; ++label)
                {
                    const Zone zone = static_cast<Zone>(label);
                    if (!isPresent[label] || zone == Zone::Yard)
                    {
                        continue;
                    }
                    // What hides under a road or a house may go on there. That counts for pavements only.
                    const bool isNatural = IsNatural(label);
                    Mask mask(part.Width(), part.Height());
                    Mask wide(part.Width(), part.Height());
                    for (std::size_t i = 0; i < part.Size(); ++i)
                    {
                        mask.Data()[i] = part.Data()[i] == label;
                        wide.Data()[i] = part.Data()[i] == label || (!isNatural && part.Data()[i] == kNone);
                    }
                    const float inWild = zone == Zone::Sand                                              ? 3.2f
                                         : zone == Zone::RedRock                                         ? 3.7f
                                         : zone == Zone::City || zone == Zone::Lot || zone == Zone::Field ? 4.2f
                                         : zone == Zone::Rock                                            ? 5.2f
                                                                                                         : 6.2f;
                    Mask inStreets = zone == Zone::Lot ? bake::Opened(mask, 6.2f) : bake::Opened(wide, isNatural ? 3.2f : 2.2f);
                    const Mask elsewhere = bake::Opened(wide, inWild);
                    for (std::size_t i = 0; i < part.Size(); ++i)
                    {
                        inStreets.Data()[i] = streets.Data()[i] > kStreets ? inStreets.Data()[i] : elsewhere.Data()[i];
                    }
                    bake::SpreadLargest(inStreets, 2);
                    for (std::size_t i = 0; i < part.Size(); ++i)
                    {
                        if (mask.Data()[i] != 0 && inStreets.Data()[i] == 0)
                        {
                            result.Data()[i] = kNone;
                        }
                    }
                }
                Paste(result, window, core, labels);
            });
        }

        // How steep the land is, in meters per meter, without its small steps.
        Grid<float> SlopeIn(const Ground& ground, const Window& window)
        {
            constexpr int kHalf = 2;
            Grid<float> heights = bake::Shrink(Crop(ground.heights, window), kHalf);
            bake::Blur(heights, 1.4f);
            Grid<float> slopes(heights.Width(), heights.Height());
            for (int y = 0; y < slopes.Height(); ++y)
            {
                for (int x = 0; x < slopes.Width(); ++x)
                {
                    const auto at = [&](int dx, int dy) { return heights.Near(x + dx, y + dy); };
                    const float right = at(1, -1) + 2.0f * at(1, 0) + at(1, 1) - at(-1, -1) - 2.0f * at(-1, 0) - at(-1, 1);
                    const float up = at(-1, 1) + 2.0f * at(0, 1) + at(1, 1) - at(-1, -1) - 2.0f * at(0, -1) - at(1, -1);
                    slopes.At(x, y) = std::hypot(right, up) * kHeightStep / (8.0f * kHalf);
                }
            }
            bake::Blur(slopes, 1.2f);
            return bake::Enlarge(slopes, kHalf, 0, 0, window.Width(), window.Height());
        }

        // The first guess for every square meter, from what covers it.
        class Labeler
        {
        public:
            Labeler(const World& world, const Ground& ground, const Parts& parts, const Mask& roads,
                    const Workers& workers)
                : ground_(ground), workers_(workers), cover_(ground.cover)
            {
                CoverWithRocks(world, parts);
                MarkRoads(roads);
            }

            // Also finds out where the towns are.
            Grid<std::uint8_t> Label(const Grid<float>& trees, Grid<float>& town)
            {
                Grid<std::uint8_t> labels = LabelSurfaces(town);
                LabelSlopes(labels, trees, town);
                return labels;
            }

        private:
            static constexpr std::uint8_t kNearRoad = 0x80; // beside the Cover

            Cover CoverAt(int x, int y) const
            {
                return static_cast<Cover>(cover_.At(x, y) & ~kNearRoad);
            }

            bool IsNearRoad(int x, int y) const
            {
                return (cover_.At(x, y) & kNearRoad) != 0;
            }

            static bool IsMade(Cover cover)
            {
                return cover == Cover::Tarmac || cover == Cover::Rail || cover == Cover::Paved;
            }

            // A rock hides the ground under it, and with it the road in a tunnel. The concrete lining of a cave looks
            // like the rock.
            void CoverWithRocks(const World& world, const Parts& parts)
            {
                std::vector<Cover> covers(world.textures.size());
                std::ranges::transform(world.textures, covers.begin(), CoverOf);
                const FaceIndex rocks(world, kTile, [&](std::uint32_t face) { return parts.kinds[face] == Kind::Rock; });
                ForEachTile(workers_, kTile, [&](const Window& window)
                {
                    Grid<float> tops(window.Width(), window.Height(), -1e9f);
                    rocks.ForEachIn(window, [&](std::uint32_t face)
                    {
                        const auto [a, b, c] = world.At(face);
                        const Cover cover = covers[world.textureOf[face]];
                        bake::ForEachPixel(a, b, c, 1.0f, window, [&](int x, int y, float z)
                        {
                            float& top = tops.At(x - window.left, y - window.bottom);
                            if (z > top)
                            {
                                top = z;
                                if (z > ground_.HeightAt(x, y) + 0.8f)
                                {
                                    cover_.At(x, y) = static_cast<std::uint8_t>(IsMade(cover) ? Cover::Unknown : cover);
                                }
                            }
                        });
                    });
                });
            }

            void MarkRoads(const Mask& roads)
            {
                constexpr int kMargin = 12;
                constexpr float kBeside = 8.2f; // meters
                ForEachTile(workers_, kTile, [&](const Window& core)
                {
                    const Window window = core.Grown(kMargin, kMapSide);
                    const Mask nearby = bake::Widened(Crop(roads, window), kBeside);
                    for (int y = core.bottom; y < core.top; ++y)
                    {
                        for (int x = core.left; x < core.right; ++x)
                        {
                            cover_.At(x, y) |= nearby.At(x - window.left, y - window.bottom) != 0 ? kNearRoad : 0;
                        }
                    }
                });
            }

            Grid<std::uint8_t> LabelSurfaces(Grid<float>& town) const
            {
                constexpr float kSoft = 3.5f;
                const Grid<float> madeAway = ShareOf(workers_, kCoarse, kSoft, [&](int x, int y)
                                                     { return !IsNearRoad(x, y) && IsMade(CoverAt(x, y)); });
                const Grid<float> knownAway = ShareOf(workers_, kCoarse, kSoft, [&](int x, int y)
                                                      { return !IsNearRoad(x, y) && CoverAt(x, y) != Cover::Unknown; });
                const Grid<float> made = ShareOf(workers_, kCoarse, kSoft, [&](int x, int y) { return IsMade(CoverAt(x, y)); });

                Grid<std::uint8_t> labels(kMapSide, kMapSide, kNone);
                ForEachTile(workers_, kTile, [&](const Window& window)
                {
                    Grid<float> share = EnlargedIn(madeAway, kCoarse, window);
                    const Grid<float> known = EnlargedIn(knownAway, kCoarse, window);
                    for (int y = window.bottom; y < window.top; ++y)
                    {
                        for (int x = window.left; x < window.right; ++x)
                        {
                            const Cover cover = CoverAt(x, y);
                            // What lies beside a road goes on under it: the verge of a country road is grass, and not a
                            // ragged strip of tarmac.
                            const bool isVerge = IsNearRoad(x, y) && IsMade(cover) &&
                                                 share.At(x - window.left, y - window.bottom) <
                                                     0.5f * (known.At(x - window.left, y - window.bottom) + 1e-3f);
                            labels.At(x, y) = isVerge ? kNone : LabelOf(cover);
                        }
                    }
                });
                town = ShareOf(workers_, kCoarse, 3.0f, [&](int x, int y)
                {
                    const Cover cover = CoverAt(x, y);
                    return IsMade(cover) && (cover != Cover::Rail || labels.At(x, y) == kNone);
                });
                for (std::size_t i = 0; i < town.Size(); ++i)
                {
                    town.Data()[i] = std::clamp((town.Data()[i] - 0.12f) / 0.25f, 0.0f, 1.0f);
                }
                LabelLots(labels, made);
                return labels;
            }

            static std::uint8_t LabelOf(Cover cover)
            {
                switch (cover)
                {
                case Cover::Tarmac:
                case Cover::Paved:
                    return baker::Label(Zone::City);
                case Cover::Rail:
                    return baker::Label(Zone::Yard);
                case Cover::Green:
                    return baker::Label(Zone::Green);
                case Cover::Dry:
                    return baker::Label(Zone::Dry);
                case Cover::Sand:
                    return baker::Label(Zone::Sand);
                case Cover::Earth:
                    return baker::Label(Zone::Earth);
                case Cover::Rock:
                    return baker::Label(Zone::Rock);
                case Cover::RedRock:
                    return baker::Label(Zone::RedRock);
                case Cover::Field:
                    return baker::Label(Zone::Field);
                case Cover::Unknown:
                    break;
                }
                return kNone;
            }

            // Only real yards and car parks get their own shade.
            void LabelLots(Grid<std::uint8_t>& labels, const Grid<float>& made) const
            {
                constexpr int kMargin = 16;
                constexpr float kNarrowest = 4.2f;
                constexpr std::uint32_t kSmallest = 500;
                constexpr std::uint32_t kSmallestAtRoads = 2600; // in the countryside
                Grid<std::uint8_t> lots(kMapSide, kMapSide);
                ForEachTile(workers_, kTile, [&](const Window& core)
                {
                    const Window window = core.Grown(kMargin, kMapSide);
                    Mask tarmac(window.Width(), window.Height());
                    for (int y = window.bottom; y < window.top; ++y)
                    {
                        for (int x = window.left; x < window.right; ++x)
                        {
                            tarmac.At(x - window.left, y - window.bottom) =
                                CoverAt(x, y) == Cover::Tarmac && !IsNearRoad(x, y) && labels.At(x, y) != kNone;
                        }
                    }
                    Paste(bake::Opened(tarmac, kNarrowest), window, core, lots);
                });
                const bake::Regions regions(lots, false);
                for (const bake::Regions::Run& run : regions.Runs())
                {
                    const auto& [value, area] = regions.All()[run.region];
                    if (value == 0 || area <= kSmallest)
                    {
                        continue;
                    }
                    for (int x = run.first; x <= run.last; ++x)
                    {
                        constexpr int kReach = 6;
                        const bool isSmallOne = area < kSmallestAtRoads && made.At(x / kCoarse, run.row / kCoarse) < 0.3f &&
                                                IsRoadWithin(x, run.row, kReach);
                        if (!isSmallOne)
                        {
                            labels.At(x, run.row) = baker::Label(Zone::Lot);
                        }
                    }
                }
            }

            bool IsRoadWithin(int x, int y, int reach) const
            {
                for (int ny = std::max(0, y - reach); ny <= std::min(kMapSide - 1, y + reach); ++ny)
                {
                    for (int nx = std::max(0, x - reach); nx <= std::min(kMapSide - 1, x + reach); ++nx)
                    {
                        if (IsNearRoad(nx, ny))
                        {
                            return true;
                        }
                    }
                }
                return false;
            }

            // A bare hillside is rock with one shade, gentle rocky ground is only earth, and a forest is where the trees
            // stand close together.
            void LabelSlopes(Grid<std::uint8_t>& labels, const Grid<float>& trees, const Grid<float>& town) const
            {
                constexpr int kMargin = 24;
                constexpr float kSteep = 1.02f;
                constexpr float kGentle = 0.22f;
                const Grid<float> red = ShareOf(workers_, kCoarse, 8.0f,
                                                [&](int x, int y) { return labels.At(x, y) == baker::Label(Zone::RedRock); });
                const Grid<float> gray = ShareOf(workers_, kCoarse, 8.0f,
                                                 [&](int x, int y) { return labels.At(x, y) == baker::Label(Zone::Rock); });
                ForEachTile(workers_, kTile, [&](const Window& core)
                {
                    const Window window = core.Grown(kMargin, kMapSide);
                    const Grid<float> slopes = SlopeIn(ground_, window);
                    const Grid<float> crowns = EnlargedIn(trees, kMedium, core);
                    const Grid<float> streets = EnlargedIn(town, kCoarse, core);
                    const Grid<float> redHere = EnlargedIn(red, kCoarse, core);
                    const Grid<float> grayHere = EnlargedIn(gray, kCoarse, core);
                    for (int y = core.bottom; y < core.top; ++y)
                    {
                        for (int x = core.left; x < core.right; ++x)
                        {
                            const int cx = x - core.left;
                            const int cy = y - core.bottom;
                            const float slope = slopes.At(x - window.left, y - window.bottom);
                            std::uint8_t& label = labels.At(x, y);
                            Zone zone = static_cast<Zone>(label);
                            if (IsNatural(label) && slope > kSteep && zone != Zone::Rock && zone != Zone::RedRock &&
                        zone != Zone::Sand)
                            {
                                zone = redHere.At(cx, cy) > grayHere.At(cx, cy) ? Zone::RedRock : Zone::Rock;
                            }
                            else if ((zone == Zone::Rock || zone == Zone::RedRock) && slope < kGentle)
                            {
                                zone = Zone::Earth;
                            }
                            const bool canHaveTrees = zone == Zone::Green || zone == Zone::Dry || zone == Zone::Earth ||
                                                      zone == Zone::Rock;
                            if (canHaveTrees && crowns.At(cx, cy) > 0.36f && streets.At(cx, cy) < 0.35f)
                            {
                                zone = Zone::Forest;
                            }
                            label = ground_.land.At(x, y) != 0 ? baker::Label(zone) : kNone;
                        }
                    }
                });
            }

            const Ground& ground_;
            const Workers& workers_;
            Grid<std::uint8_t> cover_;
        };

        constexpr float kStrongest = 254.0f;

        std::uint8_t PackStrength(float share)
        {
            return static_cast<std::uint8_t>(std::clamp(share * kStrongest + 0.5f, 0.0f, kStrongest));
        }

        // Calls job(block) for small squares of a window. Most of them have only one zone, or no coast, and need no work.
        template <typename Job>
        void ForEachBlock(const Window& window, Job&& job)
        {
            constexpr int kSide = 128;
            for (int y = window.bottom; y < window.top; y += kSide)
            {
                for (int x = window.left; x < window.right; x += kSide)
                {
                    job(Window{x, y, std::min(x + kSide, window.right), std::min(y + kSide, window.top)});
                }
            }
        }

        void FillWindow(Grid<std::uint8_t>& picture, const Window& window, const Window& block, std::uint8_t value)
        {
            for (int y = block.bottom; y < block.top; ++y)
            {
                std::fill_n(picture.Row(y - window.bottom) + (block.left - window.left), block.Width(), value);
            }
        }

        // The value of all pixels of a window, or -1 if they differ.
        int OnlyValueIn(const Grid<std::uint8_t>& picture, const Window& window)
        {
            const std::uint8_t value = picture.At(window.left, window.bottom);
            for (int y = window.bottom; y < window.top; ++y)
            {
                const std::uint8_t* row = picture.Row(y);
                std::uint8_t differs = 0;
                for (int x = window.left; x < window.right; ++x)
                {
                    differs |= row[x] ^ value;
                }
                if (differs != 0)
                {
                    return -1;
                }
            }
            return value;
        }

        // How far the borders of the zones are smoothed, in meters: gentle curves in the wild, close to the real shapes in
        // towns.
        struct Softness
        {
            float town;
            float wild;
        };
        constexpr Softness kNear{1.1f, 4.2f};
        constexpr Softness kFar{4.0f, 9.0f};

        // Makes the fields for a window in pixels, each of which is a square of `shrink` labels. A label stands for a square
        // of `cell` meters.
        ZoneFields MakeFields(const Grid<std::uint8_t>& labels, int shrink, int cell, const Window& window,
                              const Grid<float>& townShare, const Softness& softness)
        {
            constexpr int kHalf = 2;
            const auto pixel = static_cast<float>(shrink * cell);
            const float inTowns = softness.town / pixel;
            const float inWild = softness.wild / pixel;
            // Even, so the halves of the squares of all windows are the same.
            const int margin = kHalf * static_cast<int>(std::ceil(4.0f * inWild / kHalf)) + 2 * kHalf;

            ZoneFields fields{window, shrink * cell, Grid<std::uint8_t>(window.Width(), window.Height()), {}};
            const auto strengthOf = [&](std::uint8_t label) -> Grid<std::uint8_t>&
            {
                Grid<std::uint8_t>& strength = fields.strengths[label];
                if (strength.Empty())
                {
                    strength = Grid<std::uint8_t>(window.Width(), window.Height());
                }
                return strength;
            };
            ForEachBlock(window, [&](const Window& block)
            {
                const Window whole = block.Grown(margin, labels.Width() / shrink);
                const Window all{whole.left * shrink, whole.bottom * shrink, whole.right * shrink, whole.top * shrink};
                if (const int only = OnlyValueIn(labels, all); only >= 0)
                {
                    const auto label = static_cast<std::uint8_t>(only);
                    FillWindow(fields.zones, window, block, label);
                    FillWindow(strengthOf(label), window, block, static_cast<std::uint8_t>(kStrongest));
                    return;
                }
                const Grid<std::uint8_t> part = Crop(labels, all);
                std::array<bool, 256> isPresent{};
                for (std::size_t i = 0; i < part.Size(); ++i)
                {
                    isPresent[part.Data()[i]] = true;
                }
                Grid<float> town = EnlargedIn(townShare, kCoarse / (shrink * cell), block);
                float least = 1.0f;
                float most = 0.0f;
                for (std::size_t i = 0; i < town.Size(); ++i)
                {
                    town.Data()[i] = std::min(town.Data()[i] * 1.3f, 1.0f);
                    least = std::min(least, town.Data()[i]);
                    most = std::max(most, town.Data()[i]);
                }

                const std::ptrdiff_t left = block.left - whole.left;
                Grid<std::uint8_t> best(block.Width(), block.Height());
                for (std::uint8_t label = 0; label < kZoneCount; ++label)
                {
                    if (!isPresent[label])
                    {
                        continue;
                    }
                    Mask mask(part.Width(), part.Height());
                    for (std::size_t i = 0; i < part.Size(); ++i)
                    {
                        mask.Data()[i] = part.Data()[i] == label;
                    }
                    Grid<float> sharp = bake::Shrink(mask, shrink);
                    Grid<float> soft;
                    if (least < 1.0f)
                    {
                        soft = bake::Shrink(sharp, kHalf);
                        bake::Blur(soft, inWild / kHalf);
                        soft = bake::Enlarge(soft, kHalf, 0, 0, whole.Width(), whole.Height());
                    }
                    if (most > 0.0f)
                    {
                        bake::Blur(sharp, inTowns);
                    }
                    const Grid<float>& other = least < 1.0f ? soft : sharp;
                    Grid<std::uint8_t>& strength = strengthOf(label);
                    for (int y = 0; y < block.Height(); ++y)
                    {
                        const float* a = sharp.Row(y + block.bottom - whole.bottom) + left;
                        const float* b = other.Row(y + block.bottom - whole.bottom) + left;
                        const float* t = town.Row(y);
                        std::uint8_t* bestSoFar = best.Row(y);
                        std::uint8_t* out = strength.Row(y + block.bottom - window.bottom) + (block.left - window.left);
                        std::uint8_t* zone = fields.zones.Row(y + block.bottom - window.bottom) + (block.left - window.left);
                        for (int x = 0; x < block.Width(); ++x)
                        {
                            out[x] = PackStrength(b[x] + (a[x] - b[x]) * t[x]);
                        }
                        for (int x = 0; x < block.Width(); ++x)
                        {
                            zone[x] = out[x] > bestSoFar[x] ? label : zone[x];
                            bestSoFar[x] = std::max(bestSoFar[x], out[x]);
                        }
                    }
                }
            });
            return fields;
        }
    }

    Grid<float> FindTreeCover(const files::Level& level, const files::Archives& archives, const Workers& workers)
    {
        static const bake::Pattern trees(
            R"(tree|veg_|palm|pine|_fir|elm|oak|cedar|redwood|bush|cypress|poplar|willow|birch|locust|hazel|ash\d|spruce|copse)");
        static const bake::Pattern others(
            R"(^lod|lod_|light|lamp|pot|planter|box|sign|shop|crate|table|chair|canopy|hydrant|dead|cact|agave|scrub|scrb|fern)");
        std::map<int, std::vector<files::Placement>> placements;
        constexpr int kNoon = 12;
        for (const files::Placement& placement : files::OutdoorPlacements(level, kNoon, {}))
        {
            const std::string& model = level.objects.at(placement.object).model;
            if (trees.IsIn(model) && !others.IsIn(model))
            {
                placements[placement.object].push_back(placement);
            }
        }

        // The triangles of all crowns, by the tile of the map that their tree stands in.
        std::vector<std::vector<std::array<Vec3, 3>>> tiles(static_cast<std::size_t>(kTiles) * kTiles);
        for (const auto& [object, places] : placements)
        {
            files::Model model;
            try
            {
                model = files::ReadModel(archives.Read(level.objects.at(object).model + ".dff"), files::ModelParts::AtTheOrigin);
            }
            catch (const files::FileError& error)
            {
                log::Warning("Map: a tree is left out: {}", error.what());
                continue;
            }
            for (const files::Placement& placement : places)
            {
                const Place place(placement);
                const int x = PixelOf(placement.position.x, kTile);
                const int y = PixelOf(placement.position.y, kTile);
                if (x < 0 || y < 0 || x >= kTiles || y >= kTiles)
                {
                    continue;
                }
                std::vector<std::array<Vec3, 3>>& tile = tiles[static_cast<std::size_t>(y) * kTiles + x];
                for (const files::ModelTriangle& triangle : model.triangles)
                {
                    const auto& [a, b, c] = triangle.corners;
                    tile.push_back({place(model.corners[a]), place(model.corners[b]), place(model.corners[c])});
                }
            }
        }

        // Single trees disappear, and crowns that almost touch become one shape.
        Grid<float> cover(kMapSide / kMedium, kMapSide / kMedium);
        ForEachTile(workers, kTile, [&](const Window& core)
        {
            constexpr int kMargin = 16;
            const Window window = core.Grown(kMargin, kMapSide);
            Grid<float> crowns(window.Width(), window.Height());
            const int column = core.left / kTile;
            const int row = core.bottom / kTile;
            for (int y = std::max(0, row - 1); y <= std::min(kTiles - 1, row + 1); ++y)
            {
                for (int x = std::max(0, column - 1); x <= std::min(kTiles - 1, column + 1); ++x)
                {
                    for (const auto& [a, b, c] : tiles[static_cast<std::size_t>(y) * kTiles + x])
                    {
                        bake::ForEachPixel(a, b, c, 1.0f, window, [&](int px, int py, float)
                                           { crowns.At(px - window.left, py - window.bottom) = 1.0f; });
                    }
                }
            }
            const auto sharpen = [&](float low, float width)
            {
                for (std::size_t i = 0; i < crowns.Size(); ++i)
                {
                    crowns.Data()[i] = std::clamp((crowns.Data()[i] - low) / width, 0.0f, 1.0f);
                }
            };
            bake::Blur(crowns, 2.7f);
            sharpen(0.27f, 0.13f);
            bake::Blur(crowns, 1.2f);
            sharpen(0.35f, 0.30f);
            for (int y = core.bottom; y < core.top; ++y)
            {
                for (int x = core.left; x < core.right; ++x)
                {
                    cover.At(x / kMedium, y / kMedium) += crowns.At(x - window.left, y - window.bottom) / (kMedium * kMedium);
                }
            }
        });
        bake::Blur(cover, 4.2f);
        return cover;
    }

    ZoneMap::ZoneMap(const World& world, const Ground& ground, const Parts& parts, const Mask& roads,
                     const Grid<float>& trees, const Workers& workers)
        : ground_(&ground)
    {
        labels_ = Labeler(world, ground, parts, roads, workers).Label(trees, town_);
        const auto sizes = [](float usual, std::initializer_list<std::pair<Zone, float>> others)
        {
            Sizes result;
            result.fill(usual);
            for (const auto& [zone, size] : others)
            {
                result[Label(zone)] = size;
            }
            return result;
        };
        LeaveOutThin(labels_, town_, workers);
        LeaveOutSmall(labels_,
                      sizes(1200.0f, {{Zone::City, 420.0f}, {Zone::Lot, 420.0f}, {Zone::Yard, 200.0f}, {Zone::Sand, 500.0f},
                                      {Zone::Field, 900.0f}, {Zone::Forest, 3500.0f}}),
                      &town_);
        Spread(labels_, workers);
        LeaveOutSmall(labels_,
                      sizes(1600.0f, {{Zone::City, 500.0f}, {Zone::Lot, 500.0f}, {Zone::Yard, 200.0f}, {Zone::Sand, 600.0f},
                                      {Zone::Forest, 3000.0f}}),
                      &town_);
        Spread(labels_, workers);

        // Wide areas of earth are the desert.
        constexpr std::uint32_t kDesert = 90000;
        const bake::Regions regions(labels_, true);
        for (const bake::Regions::Run& run : regions.Runs())
        {
            const auto& [value, area] = regions.All()[run.region];
            if (value == Label(Zone::Earth) && area > kDesert)
            {
                std::fill(labels_.Row(run.row) + run.first, labels_.Row(run.row) + run.last + 1, Label(Zone::Desert));
            }
        }

        const auto isLand = [&](int x, int y) { return ground.land.At(x, y) != 0; };
        const Grid<float> landShare = ShareOf(workers, kCoarse, 5.0f, isLand);
        sand_ = ShareOf(workers, kCoarse, 5.0f,
                        [&](int x, int y) { return isLand(x, y) && labels_.At(x, y) == Label(Zone::Sand); });
        for (std::size_t i = 0; i < sand_.Size(); ++i)
        {
            sand_.Data()[i] = std::clamp(sand_.Data()[i] / (landShare.Data()[i] + 0.05f) * 1.8f - 0.3f, 0.0f, 1.0f);
        }
        softLand_ = ShareOf(workers, kMedium, 3.6f, isLand);
        quays_ = bake::Enlarge(town_, kCoarse / kMedium, 0, 0, kMapSide / kMedium, kMapSide / kMedium);
        bake::SpreadLargest(quays_, 3);
        bake::Blur(quays_, 2.0f);

        // The shapes for the view of the whole state are made from the smooth ones.
        farLabels_ = Grid<std::uint8_t>(kMapSide / kFarCell, kMapSide / kFarCell);
        const auto smooth = [&](const Window& window)
        {
            Paste(MakeFields(labels_, kFarCell, 1, window, town_, kNear).zones, window, window, farLabels_);
        };
        ForEachTile(workers, kTile, smooth, farLabels_.Width());
        constexpr float kPixels = 1.0f / (kFarCell * kFarCell); // for a square meter
        LeaveOutSmall(farLabels_,
                      sizes(12000.0f * kPixels, {{Zone::City, 9000.0f * kPixels}, {Zone::Lot, 9000.0f * kPixels},
                                                 {Zone::Yard, 9000.0f * kPixels}, {Zone::Sand, 2500.0f * kPixels}}),
                      nullptr);
        for (std::size_t i = 0; i < farLabels_.Size(); ++i)
        {
            std::uint8_t& label = farLabels_.Data()[i];
            label = label == Label(Zone::Lot) ? Label(Zone::City) : label;
        }
        Spread(farLabels_, workers);
    }

    ZoneFields ZoneMap::FieldsIn(const Window& window) const
    {
        return MakeFields(labels_, 1, 1, window, town_, kNear);
    }

    ZoneFields ZoneMap::FarFieldsIn(const Window& window) const
    {
        const Window pixels{window.left / kFarCell, window.bottom / kFarCell, window.right / kFarCell, window.top / kFarCell};
        return MakeFields(farLabels_, 1, kFarCell, pixels, town_, kFar);
    }

    Grid<std::uint8_t> ZoneMap::LandIn(const Window& window) const
    {
        // Farther away from the coast there is nothing to compute.
        constexpr int kMargin = 48;
        constexpr int kSoft = 14;
        Grid<std::uint8_t> result(window.Width(), window.Height());
        ForEachBlock(window, [&](const Window& block)
        {
            if (const int only = OnlyValueIn(ground_->land, block.Grown(kMargin, kMapSide)); only >= 0)
            {
                FillWindow(result, window, block, static_cast<std::uint8_t>(only * kStrongest));
                return;
            }
            const Window whole = block.Grown(kSoft, kMapSide);
            const Grid<std::uint8_t> land = Crop(ground_->land, whole);
            Grid<float> sharp(whole.Width(), whole.Height());
            std::copy(land.Data(), land.Data() + land.Size(), sharp.Data());
            Grid<float> soft = sharp;
            bake::Blur(sharp, 1.0f);
            bake::Blur(soft, 3.4f);
            const Grid<float> quays = EnlargedIn(quays_, kMedium, block);
            const Grid<float> sand = EnlargedIn(sand_, kCoarse, block);
            const Grid<float> beach = EnlargedIn(softLand_, kMedium, block);
            for (int y = 0; y < block.Height(); ++y)
            {
                const std::ptrdiff_t left = block.left - whole.left;
                const float* a = soft.Row(y + block.bottom - whole.bottom) + left;
                const float* b = sharp.Row(y + block.bottom - whole.bottom) + left;
                std::uint8_t* out = result.Row(y + block.bottom - window.bottom) + (block.left - window.left);
                for (int x = 0; x < block.Width(); ++x)
                {
                    const float wild = a[x] + (beach.At(x, y) - a[x]) * sand.At(x, y);
                    out[x] = PackStrength(wild + (b[x] - wild) * quays.At(x, y));
                }
            }
        });
        return result;
    }

    float ZoneMap::TownAt(float x, float y) const
    {
        return bake::Between(town_, (x - kMapStart) / kCoarse, (y - kMapStart) / kCoarse);
    }

    Grid<float> ZoneMap::TownIn(const Window& window) const
    {
        return EnlargedIn(town_, kCoarse, window);
    }

    Zone ZoneMap::FarZoneAt(const Vec3& place) const
    {
        return static_cast<Zone>(farLabels_.Near(PixelOf(place.x, kFarCell), PixelOf(place.y, kFarCell)));
    }
}
