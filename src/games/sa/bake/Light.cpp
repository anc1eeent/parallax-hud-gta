#include "games/sa/bake/Light.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <utility>

#include "core/bake/Filters.h"
#include "core/bake/Tiles.h"
#include "games/sa/bake/FaceIndex.h"
#include "games/sa/bake/Shading.h"

namespace parallax::sa::baker
{
    namespace
    {
        constexpr float kCell = LandHeights::kCell;
        constexpr int kSide = LandHeights::kSide;

        // The squares that the picture is worked on in, in pixels, and how far they look beyond their borders.
        constexpr int kTile = 512;
        constexpr int kMargin = 112;

        constexpr float kNothing = -1e4f; // meters

        // What the light falls on, and what it needs to know about it.
        struct Things
        {
            const World& world;
            const Ground& ground;
            const FaceIndex& houses;
            const RoadShapes& roads;
            const LandHeights& heights;
            const WaterMap& water;
            const ZoneMap& zones;
        };

        // Fills what is narrower than 2 * reach + 1 pixels, or takes it away.
        void Close(Grid<float>& picture, int reach)
        {
            bake::SpreadLargest(picture, reach);
            bake::SpreadSmallest(picture, reach);
        }

        void Open(Grid<float>& picture, int reach)
        {
            bake::SpreadSmallest(picture, reach);
            bake::SpreadLargest(picture, reach);
        }

        bool HasAny(const Mask& mask)
        {
            return std::any_of(mask.Data(), mask.Data() + mask.Size(), [](std::uint8_t value) { return value != 0; });
        }

        Grid<float> SoftCopy(const Mask& mask, float softness)
        {
            Grid<float> result(mask.Width(), mask.Height());
            std::copy(mask.Data(), mask.Data() + mask.Size(), result.Data());
            bake::Blur(result, softness);
            return result;
        }

        // Makes the light for one square of the map. The steps depend on each other in this order.
        class LightTile
        {
        public:
            LightTile(const Window& core, const Things& things)
                : core_(core), window_(core.Grown(kMargin, kSide)), things_(things), ground_(NewGrid(0.0f)),
                  decks_(NewGrid(kNothing)), tops_(NewGrid(kNothing)), isDeck_(window_.Width(), window_.Height()),
                  isDry_(window_.Width(), window_.Height()), isTown_(window_.Width(), window_.Height()),
                  isRoad_(window_.Width(), window_.Height())
            {
            }

            void Make(LightMaps& maps)
            {
                ReadPictures();
                PlaceGround(maps);
                PlaceTops(maps);
                PlaceRoads();
                PlaceWater();
                Grid<float> light = MakeRelief();
                AddShade(light);
                for (int y = core_.bottom; y < core_.top; ++y)
                {
                    const float* in = light.Row(y - window_.bottom) + (core_.left - window_.left);
                    std::uint8_t* out = maps.light.Row(y) + core_.left;
                    for (int x = 0; x < core_.Width(); ++x)
                    {
                        out[x] = static_cast<std::uint8_t>(std::clamp(in[x] * 127.5f + 0.5f, 0.0f, 255.0f));
                    }
                }
            }

        private:
            Grid<float> NewGrid(float value) const
            {
                return Grid<float>(window_.Width(), window_.Height(), value);
            }

            // The window of this square in a picture with a pixel for each square meter.
            Window InMeters() const
            {
                const auto toMeters = [](int pixel) { return static_cast<int>(static_cast<float>(pixel) * kCell); };
                return {toMeters(window_.left), toMeters(window_.bottom), toMeters(window_.right), toMeters(window_.top)};
            }

            // Calls use(i, x, y) for every pixel: its number, and the square meter in which its middle lies.
            template <typename Use>
            void ForEachPlace(Use&& use) const
            {
                std::size_t i = 0;
                for (int row = window_.bottom; row < window_.top; ++row)
                {
                    const int y = static_cast<int>((static_cast<float>(row) + 0.5f) * kCell);
                    for (int column = window_.left; column < window_.right; ++column, ++i)
                    {
                        use(i, static_cast<int>((static_cast<float>(column) + 0.5f) * kCell), y);
                    }
                }
            }

            void ReadPictures()
            {
                constexpr std::uint8_t kShore = 127;
                constexpr float kTown = 0.3f;
                const Window meters = InMeters();
                const Grid<std::uint8_t> land = things_.zones.LandIn(meters);
                const Grid<float> town = things_.zones.TownIn(meters);
                const Mask& roads = things_.roads.mask;
                ForEachPlace([&](std::size_t i, int x, int y)
                {
                    isDry_.Data()[i] = land.At(x - meters.left, y - meters.bottom) > kShore;
                    isTown_.Data()[i] = town.At(x - meters.left, y - meters.bottom) > kTown;
                    std::uint8_t road = 0;
                    for (int ny = y - 1; ny <= y + 1; ++ny)
                    {
                        for (int nx = x - 1; nx <= x + 1; ++nx)
                        {
                            road |= roads.Near(nx, ny);
                        }
                    }
                    isRoad_.Data()[i] = road;
                });
            }

            // The light falls on what the map really draws: its land, then the bridges above it.
            void PlaceGround(LightMaps& maps)
            {
                constexpr float kAbove = 0.8f;
                const HeightMap land = bake::Crop(things_.heights.land, window_);
                const HeightMap decks = bake::Crop(things_.heights.decks, window_);
                ForEachPlace([&](std::size_t i, int x, int y)
                {
                    const std::int16_t height = land.Data()[i];
                    ground_.Data()[i] = height == LandHeights::kNone ? things_.ground.HeightAt(x, y) : height * kHeightStep;
                    if (decks.Data()[i] != LandHeights::kNone)
                    {
                        decks_.Data()[i] = decks.Data()[i] * kHeightStep;
                        isDeck_.Data()[i] = 1;
                    }
                });
                Close(ground_, 3);
                const Mask hides = FindAprons(land);
                for (int y = core_.bottom; y < core_.top; ++y)
                {
                    for (int x = core_.left; x < core_.right; ++x)
                    {
                        const int wx = x - window_.left;
                        const int wy = y - window_.bottom;
                        const std::int16_t height = land.At(wx, wy);
                        maps.surface.At(x, y) = hides.At(wx, wy) != 0 ? std::max(height, decks.At(wx, wy)) : height;
                    }
                }
                for (std::size_t i = 0; i < isDeck_.Size(); ++i)
                {
                    isDeck_.Data()[i] = isDeck_.Data()[i] != 0 && decks_.Data()[i] > ground_.Data()[i] + kAbove;
                    decks_.Data()[i] = isDeck_.Data()[i] != 0 ? decks_.Data()[i] : kNothing;
                }
            }

            // A deck as wide as an apron hides what is under it like the ground does.
            Mask FindAprons(const HeightMap& land) const
            {
                constexpr float kSameHeight = 1.5f;
                constexpr int kAround = 20;
                constexpr float kWide = 12.2f; // pixels
                Mask result(window_.Width(), window_.Height());
                if (!HasAny(isDeck_))
                {
                    return result;
                }
                Grid<float> nearby = decks_;
                bake::SpreadLargest(nearby, kAround);
                Mask isLevel = isDeck_;
                for (std::size_t i = 0; i < isLevel.Size(); ++i)
                {
                    if (land.Data()[i] != LandHeights::kNone)
                    {
                        isLevel.Data()[i] |= std::fabs(land.Data()[i] * kHeightStep - nearby.Data()[i]) < kSameHeight;
                    }
                }
                isLevel = bake::Opened(isLevel, kWide);
                ForEachPlace([&](std::size_t i, int x, int y)
                {
                    const bool isGround = std::fabs(decks_.Data()[i] - things_.ground.HeightAt(x, y)) < 1.0f;
                    result.Data()[i] = isDeck_.Data()[i] != 0 && (isGround || isLevel.Data()[i] != 0);
                });
                return result;
            }

            // Houses and bridges.
            void PlaceTops(LightMaps& maps)
            {
                const Window meters = InMeters();
                things_.houses.ForEachIn(meters, [&](std::uint32_t face)
                {
                    const auto [a, b, c] = things_.world.At(face);
                    Draw(a, b, c, tops_);
                });
                for (std::size_t i = 0; i < tops_.Size(); ++i)
                {
                    tops_.Data()[i] = std::max(tops_.Data()[i], decks_.Data()[i]);
                }
                for (int y = core_.bottom; y < core_.top; ++y)
                {
                    for (int x = core_.left; x < core_.right; ++x)
                    {
                        const int wx = x - window_.left;
                        const int wy = y - window_.bottom;
                        const float middleX = (static_cast<float>(x) + 0.5f) * kCell;
                        const float middleY = (static_cast<float>(y) + 0.5f) * kCell;
                        const float ground = things_.ground.HeightAt(static_cast<int>(middleX), static_cast<int>(middleY));
                        const float own = std::max(tops_.At(wx, wy) - ground_.At(wx, wy), 0.0f);
                        float& top = maps.tops.At(static_cast<int>(middleX) / LightMaps::kTopCell,
                                                  static_cast<int>(middleY) / LightMaps::kTopCell);
                        top = std::max(top, std::max(ground, 0.0f) + own);
                    }
                }
            }

            void Draw(const Vec3& a, const Vec3& b, const Vec3& c, Grid<float>& picture) const
            {
                bake::ForEachSpan(a, b, c, kCell, window_, [&](int y, int first, int last, float z, float slope)
                {
                    float* row = picture.Row(y - window_.bottom) - window_.left;
                    for (int x = first; x <= last; ++x, z += slope)
                    {
                        row[x] = std::max(row[x], z);
                    }
                });
            }

            // On a bridge the road receives the light, else the ground does.
            void PlaceRoads()
            {
                constexpr float kAbove = 1.8f;
                Grid<float> roads = NewGrid(kNothing);
                const float left = kMapStart + static_cast<float>(window_.left) * kCell;
                const float right = kMapStart + static_cast<float>(window_.right) * kCell;
                const float bottom = kMapStart + static_cast<float>(window_.bottom) * kCell;
                const float top = kMapStart + static_cast<float>(window_.top) * kCell;
                for (const RoadSheet& sheet : things_.roads.sheets)
                {
                    for (const auto& [a, b, c] : sheet.triangles)
                    {
                        if (std::max({a.x, b.x, c.x}) > left && std::min({a.x, b.x, c.x}) < right &&
                            std::max({a.y, b.y, c.y}) > bottom && std::min({a.y, b.y, c.y}) < top)
                        {
                            Draw(a, b, c, roads);
                        }
                    }
                }
                for (std::size_t i = 0; i < roads.Size(); ++i)
                {
                    if (roads.Data()[i] > ground_.Data()[i] + kAbove)
                    {
                        decks_.Data()[i] = std::max(decks_.Data()[i], roads.Data()[i]);
                        isDeck_.Data()[i] = 1;
                    }
                }
                hasDecks_ = HasAny(isDeck_);
                if (!hasDecks_)
                {
                    return;
                }
                // Narrow gaps between the plates of a deck are no pits.
                constexpr int kGap = 3;
                Mask closed = isDeck_;
                bake::SpreadLargest(closed, kGap);
                bake::SpreadSmallest(closed, kGap);
                Grid<float> nearby = decks_;
                bake::SpreadLargest(nearby, kGap);
                for (std::size_t i = 0; i < closed.Size(); ++i)
                {
                    decks_.Data()[i] = closed.Data()[i] != 0 && isDeck_.Data()[i] == 0 ? nearby.Data()[i] : decks_.Data()[i];
                }
                isDeck_ = std::move(closed);
            }

            // Finds the surface that receives the light, and what casts a shade on it.
            void PlaceWater()
            {
                constexpr float kTallest = 40.0f; // taller things cast no longer shadow
                const Grid<float> water = things_.water.Draw(window_, kCell);
                surface_ = NewGrid(0.0f);
                for (std::size_t i = 0; i < ground_.Size(); ++i)
                {
                    const bool isDry = isDry_.Data()[i] != 0;
                    const float level = water.Data()[i] != kNoWater ? water.Data()[i] : isDry ? kNothing : 0.0f;
                    float& ground = ground_.Data()[i];
                    ground = isDry ? ground : std::min(ground, level);
                    surface_.Data()[i] = std::max({ground, decks_.Data()[i], level});
                }
                Close(surface_, 4);
                casters_ = surface_;
                Open(casters_, 2);
                for (std::size_t i = 0; i < casters_.Size(); ++i)
                {
                    casters_.Data()[i] = std::min(std::max(casters_.Data()[i], tops_.Data()[i]), surface_.Data()[i] + kTallest);
                }
            }

            // How bright the slopes are.
            Grid<float> MakeRelief()
            {
                FillUnderDecks();
                SmoothTowns();
                Grid<float> light = LightOnSlopes(ground_, 1.5f, kCell, 0.45f);
                // Wide blurs are cheaper on a smaller picture, and look the same.
                struct Scale
                {
                    int factor;
                    float softness; // pixels
                    float weight;
                };
                constexpr Scale kScales[] = {{2, 4.0f, 0.35f}, {4, 11.0f, 0.20f}};
                for (const auto& [factor, softness, weight] : kScales)
                {
                    const Grid<float> coarse = LightOnSlopes(bake::Shrink(ground_, factor), softness / static_cast<float>(factor),
                                                             kCell * static_cast<float>(factor), weight);
                    const Grid<float> part = bake::Enlarge(coarse, factor, 0, 0, light.Width(), light.Height());
                    for (std::size_t i = 0; i < light.Size(); ++i)
                    {
                        light.Data()[i] += part.Data()[i];
                    }
                }

                // The sea has no relief, and neither has a bridge. A street stays clean: only a hint of the slope under it.
                constexpr float kOnStreet = 0.62f;
                const Grid<float> land = SoftCopy(isDry_, 1.2f);
                const Grid<float> streets = SoftCopy(isRoad_, 0.7f);
                Mask decks = isDeck_;
                bake::SpreadLargest(decks, 1);
                const Grid<float> bridges = SoftCopy(decks, 0.7f);
                for (std::size_t i = 0; i < light.Size(); ++i)
                {
                    const float onLand = std::clamp(land.Data()[i] * 2.0f - 1.0f, 0.0f, 1.0f);
                    const float offBridge = 1.0f - bridges.Data()[i];
                    const float offStreet = 1.0f - kOnStreet * streets.Data()[i] * offBridge;
                    light.Data()[i] = 1.0f + (Relief(light.Data()[i]) - 1.0f) * onLand * offBridge * offStreet;
                }
                return light;
            }

            // How much light the slopes of a surface get compared with level ground, times the weight.
            static Grid<float> LightOnSlopes(Grid<float> heights, float softness, float cell, float weight)
            {
                bake::Blur(heights, softness);
                Grid<float> light(heights.Width(), heights.Height());
                const float factor = 1.0f / (8.0f * cell);
                for (int y = 0; y < light.Height(); ++y)
                {
                    const float* below = heights.Row(std::max(y - 1, 0));
                    const float* row = heights.Row(y);
                    const float* above = heights.Row(std::min(y + 1, light.Height() - 1));
                    float* out = light.Row(y);
                    for (int x = 1; x + 1 < light.Width(); ++x)
                    {
                        const float east = (below[x + 1] + 2.0f * row[x + 1] + above[x + 1] -
                                            below[x - 1] - 2.0f * row[x - 1] - above[x - 1]) * factor;
                        const float north = (above[x - 1] + 2.0f * above[x] + above[x + 1] -
                                             below[x - 1] - 2.0f * below[x] - below[x + 1]) * factor;
                        out[x] = weight * (kLight.z - east * kLight.x - north * kLight.y) /
                                 (std::sqrt(east * east + north * north + 1.0f) * kLight.z);
                    }
                    out[0] = out[1];
                    out[light.Width() - 1] = out[light.Width() - 2];
                }
                return light;
            }

            // The relief knows nothing of what lies under a bridge or in a tunnel: there it continues the ground beside.
            void FillUnderDecks()
            {
                if (!hasDecks_)
                {
                    return;
                }
                constexpr float kLeast = 0.02f;
                Mask hidden = isDeck_;
                bake::SpreadLargest(hidden, 2);
                Grid<float> shares = NewGrid(0.0f);
                Grid<float> heights = NewGrid(0.0f);
                for (std::size_t i = 0; i < hidden.Size(); ++i)
                {
                    shares.Data()[i] = hidden.Data()[i] != 0 ? 0.0f : 1.0f;
                    heights.Data()[i] = hidden.Data()[i] != 0 ? 0.0f : ground_.Data()[i];
                }
                constexpr int kFactor = 4;
                const auto soften = [](const Grid<float>& picture)
                {
                    Grid<float> coarse = bake::Shrink(picture, kFactor);
                    bake::Blur(coarse, 3.5f);
                    return bake::Enlarge(coarse, kFactor, 0, 0, picture.Width(), picture.Height());
                };
                shares = soften(shares);
                heights = soften(heights);
                for (std::size_t i = 0; i < hidden.Size(); ++i)
                {
                    if (hidden.Data()[i] != 0 && shares.Data()[i] >= kLeast)
                    {
                        ground_.Data()[i] = heights.Data()[i] / shares.Data()[i];
                    }
                }
            }

            // Kerbs, plates and gutters of a town cast no lines on the map.
            void SmoothTowns()
            {
                if (!HasAny(isTown_))
                {
                    return;
                }
                constexpr float kLow = 1.6f;
                Grid<float> smooth = ground_;
                Open(smooth, 3);
                Close(smooth, 3);
                for (std::size_t i = 0; i < smooth.Size(); ++i)
                {
                    if (isTown_.Data()[i] != 0 && std::fabs(ground_.Data()[i] - smooth.Data()[i]) < kLow)
                    {
                        ground_.Data()[i] = smooth.Data()[i];
                    }
                }
            }

            // The shade at the foot of walls and their shadows.
            void AddShade(Grid<float>& light) const
            {
                Grid<float> shade = NewGrid(0.0f);
                Grid<float> shadow = NewGrid(0.0f);
                constexpr int kBlock = 32;
                for (int y = core_.bottom - window_.bottom; y < core_.top - window_.bottom; y += kBlock)
                {
                    for (int x = core_.left - window_.left; x < core_.right - window_.left; x += kBlock)
                    {
                        // The blurs below look a few pixels further.
                        constexpr int kMore = 3;
                        const Window block = Window{x - kMore, y - kMore, x + kBlock + kMore, y + kBlock + kMore};
                        if (HasSteps(block))
                        {
                            ShadeBlock(block, shade, shadow);
                        }
                    }
                }
                bake::Blur(shade, 0.6f);
                bake::Blur(shadow, 0.55f);
                for (std::size_t i = 0; i < light.Size(); ++i)
                {
                    const float dark = shadow.Data()[i];
                    light.Data()[i] *= 1.0f - 0.16f * std::min(shade.Data()[i] * 1.5f, 1.0f) * (1.0f - dark) - 0.17f * dark;
                }
            }

            static constexpr int kLongestShadow = 14; // pixels

            // On even ground there is no shade to look for.
            bool HasSteps(const Window& block) const
            {
                constexpr float kLowest = 1.0f; // meters
                float lowest = 1e9f;
                float highest = -1e9f;
                for (int y = block.bottom - kLongestShadow; y < block.top + kLongestShadow; ++y)
                {
                    const float* surface = surface_.Row(std::clamp(y, 0, surface_.Height() - 1));
                    const float* casters = casters_.Row(std::clamp(y, 0, casters_.Height() - 1));
                    for (int x = std::max(block.left - kLongestShadow, 0);
                         x < std::min(block.right + kLongestShadow, casters_.Width()); ++x)
                    {
                        lowest = std::min(lowest, surface[x]);
                        highest = std::max(highest, casters[x]);
                    }
                }
                return highest - lowest > kLowest;
            }

            void ShadeBlock(const Window& block, Grid<float>& shade, Grid<float>& shadow) const
            {
                const Window inner{std::max(block.left, 0), std::max(block.bottom, 0), std::min(block.right, shade.Width()),
                                   std::min(block.top, shade.Height())};
                // How much higher than here is it all around?
                struct Ring
                {
                    float radius; // pixels
                    int steps;
                };
                constexpr Ring kRings[] = {{1.1f, 8}, {2.2f, 10}};
                constexpr float kShare = 1.0f / 18.0f;
                for (const auto& [radius, steps] : kRings)
                {
                    for (int i = 0; i < steps; ++i)
                    {
                        const float angle =
                            2.0f * std::numbers::pi_v<float> * (static_cast<float>(i) + radius) / static_cast<float>(steps);
                        ForEachShifted(inner, -radius * std::cos(angle), -radius * std::sin(angle), shade,
                                       [](float caster, float surface, float& value)
                                       { value += std::clamp((caster - surface - 1.4f) / 3.0f, 0.0f, 1.0f) * kShare; });
                    }
                }
                // Does something stand between here and the sun?
                for (int i = 1; i <= 2 * kLongestShadow; ++i)
                {
                    const float distance = static_cast<float>(i) * 0.5f;
                    const float rise = distance * kCell / 0.75f;
                    ForEachShifted(inner, kSunX * distance, kSunY * distance, shadow,
                                   [rise](float caster, float surface, float& value)
                                   { value = std::max(value, std::clamp((caster - surface - rise) / 1.2f, 0.0f, 1.0f)); });
                }
            }

            // Calls use(caster, surface, value) for each pixel of a window, with the height of what stands beside it.
            template <typename Use>
            void ForEachShifted(const Window& window, float right, float up, Grid<float>& values, Use&& use) const
            {
                const int column = static_cast<int>(std::floor(right));
                const int row = static_cast<int>(std::floor(up));
                const float fx = right - static_cast<float>(column);
                const float fy = up - static_cast<float>(row);
                const float weights[4] = {(1.0f - fx) * (1.0f - fy), fx * (1.0f - fy), (1.0f - fx) * fy, fx * fy};
                const int first = std::max(window.left, -column);
                const int end = std::min(window.right, casters_.Width() - 1 - column);
                for (int y = window.bottom; y < window.top; ++y)
                {
                    const float* low = casters_.Row(std::clamp(y + row, 0, casters_.Height() - 1)) + column;
                    const float* high = casters_.Row(std::clamp(y + row + 1, 0, casters_.Height() - 1)) + column;
                    const float* surface = surface_.Row(y);
                    float* out = values.Row(y);
                    for (int x = first; x < end; ++x)
                    {
                        const float caster =
                            low[x] * weights[0] + low[x + 1] * weights[1] + high[x] * weights[2] + high[x + 1] * weights[3];
                        use(caster, surface[x], out[x]);
                    }
                }
            }

            Window core_;
            Window window_;
            const Things& things_;
            Grid<float> ground_; // the land without bridges
            Grid<float> decks_;  // kNothing where there is none
            Grid<float> tops_;   // houses and bridges
            Mask isDeck_;
            Mask isDry_;
            Mask isTown_;
            Mask isRoad_;
            bool hasDecks_ = false;
            Grid<float> surface_; // what receives the light
            Grid<float> casters_; // what takes the light away from it
        };
    }

    LightMaps MakeLight(const World& world, const Ground& ground, const Parts& parts, const std::vector<std::uint8_t>& plates,
                        const RoadShapes& roads, const LandHeights& heights, const WaterMap& water, const ZoneMap& zones,
                        const Workers& workers)
    {
        // Poles and fences cast no shadow.
        const FaceIndex houses(world, 128, [&](std::uint32_t face)
        {
            const Kind kind = parts.kinds[face];
            if (plates[face] || (kind != Kind::House && kind != Kind::Concrete))
            {
                return false;
            }
            const Part& part = parts.parts[parts.partOf[face]];
            return part.Size() > 6.0f && part.width > 2.6f && part.area > 30.0f;
        });
        LightMaps maps{Grid<std::uint8_t>(kSide, kSide), HeightMap(kSide, kSide),
                       Grid<float>(kMapSide / LightMaps::kTopCell, kMapSide / LightMaps::kTopCell)};
        const Things things{world, ground, houses, roads, heights, water, zones};
        bake::ForEachTile(
            workers, kTile, [&](const Window& core) { LightTile(core, things).Make(maps); }, kSide);

        // Beyond the edge of the map the picture repeats its last pixels.
        constexpr int kEdge = 3;
        constexpr std::uint8_t kLevel = 128;
        for (int i = 0; i < kSide; ++i)
        {
            for (int j = 0; j < kEdge; ++j)
            {
                maps.light.At(i, j) = maps.light.At(i, kSide - 1 - j) = kLevel;
                maps.light.At(j, i) = maps.light.At(kSide - 1 - j, i) = kLevel;
            }
        }
        return maps;
    }
}
