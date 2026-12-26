#include "games/sa/bake/Land.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <mutex>
#include <numbers>
#include <utility>

#include "core/bake/Filters.h"
#include "core/bake/PointIndex.h"
#include "core/bake/Regions.h"
#include "core/bake/Simplify.h"
#include "core/bake/Tiles.h"
#include "games/sa/bake/FaceIndex.h"
#include "games/sa/bake/Palette.h"
#include "games/sa/bake/Shading.h"
#include "games/sa/bake/ZoneCutter.h"

namespace parallax::sa::baker
{
    namespace
    {
        using bake::ColoredShape;
        using bake::Crop;

        constexpr int kTile = 768; // the squares that the map is worked on in, in meters

        // The water of the game that counts as sea.
        constexpr float kSeaLevel = 0.05f;

        float AreaOf(const Shape& shape)
        {
            return Length(Cross(shape[1] - shape[0], shape[2] - shape[0])) / 2.0f;
        }

        Vec3 MiddleOf(const Shape& shape)
        {
            return (shape[0] + shape[1] + shape[2]) * (1.0f / 3.0f);
        }

        // The height of the water at every place of a window or close by, and kNoWater farther away.
        Grid<float> WaterLevelIn(const WaterMap& water, const Window& window)
        {
            constexpr int kReach = 14;
            const Window whole = window.Grown(kReach + 1, kMapSide);
            Grid<float> level = water.Draw(whole);
            Mask known(level.Width(), level.Height());
            bool hasWater = false;
            for (std::size_t i = 0; i < level.Size(); ++i)
            {
                known.Data()[i] = level.Data()[i] != kNoWater;
                hasWater |= level.Data()[i] != kNoWater;
            }
            if (hasWater)
            {
                const Grid<float> distance = bake::SpreadValues(level, known);
                for (std::size_t i = 0; i < level.Size(); ++i)
                {
                    level.Data()[i] = distance.Data()[i] < kReach ? level.Data()[i] : kNoWater;
                }
            }
            const Window inner{window.left - whole.left, window.bottom - whole.bottom, window.right - whole.left,
                               window.top - whole.bottom};
            return Crop(level, inner);
        }

        // Pools and basins with walls, and a little around them. They keep the exact edges of the game; only the sea, the
        // rivers and the large lakes get a smooth coast.
        Mask FindPools(const Ground& ground, const WaterMap& water, const Workers& workers)
        {
            constexpr std::uint32_t kLargest = 30000; // square meters
            constexpr float kAround = 8.2f;           // meters
            constexpr int kMargin = 9;
            Mask pools(kMapSide, kMapSide);
            bake::ForEachTile(workers, kTile, [&](const Window& window)
            {
                const Grid<float> level = water.Draw(window);
                for (int y = window.bottom; y < window.top; ++y)
                {
                    for (int x = window.left; x < window.right; ++x)
                    {
                        pools.At(x, y) = level.At(x - window.left, y - window.bottom) > kSeaLevel && ground.land.At(x, y) == 0;
                    }
                }
            });
            const bake::Regions regions(pools, true);
            for (const bake::Regions::Run& run : regions.Runs())
            {
                if (regions.All()[run.region].area >= kLargest)
                {
                    std::fill(pools.Row(run.row) + run.first, pools.Row(run.row) + run.last + 1, std::uint8_t{0});
                }
            }
            Mask result(kMapSide, kMapSide);
            bake::ForEachTile(workers, kTile, [&](const Window& core)
            {
                const Window window = core.Grown(kMargin, kMapSide);
                bake::Paste(bake::Widened(Crop(pools, window), kAround), window, core, result);
            });
            return result;
        }

        // What the map makes of a face of the world.
        enum class Use : std::uint8_t
        {
            Nothing,
            Land,
            Deck,
        };

        // Sorts out which faces are the land and which are bridges.
        class FaceSorter
        {
        public:
            FaceSorter(const World& world, const Ground& ground, const Parts& parts, const std::vector<std::uint8_t>& plates,
                       const WaterMap& water, const Workers& workers)
                : world_(world), ground_(ground), uses_(world.faces.size())
            {
                for (std::uint32_t face = 0; face < world.faces.size(); ++face)
                {
                    const bool isDeck = (ground.faces[face] & Ground::kDeck) != 0;
                    if (parts.kinds[face] == Kind::Ground && isDeck)
                    {
                        uses_[face] = Use::Deck;
                    }
                    else if (parts.kinds[face] == Kind::Ground || parts.kinds[face] == Kind::Rock || plates[face])
                    {
                        uses_[face] = Use::Land;
                    }
                }
                FindHills(workers);
                LeaveOutDeepOnes(water, workers);
            }

            std::vector<Use> Take()
            {
                return std::move(uses_);
            }

        private:
            struct Deck
            {
                std::uint32_t face;
                Vec3 middle;
                float area;
                float share; // how much of the land around it is at its height
            };

            // A road on a hill with a tunnel in it lies over other ground, but it is no bridge: the hill is at its height
            // on both sides.
            void FindHills(const Workers& workers)
            {
                std::vector<Deck> decks;
                for (std::uint32_t face = 0; face < world_.faces.size(); ++face)
                {
                    if (uses_[face] == Use::Deck)
                    {
                        const Triangle triangle = world_.At(face);
                        decks.push_back({face, triangle.Middle(), Length(triangle.Across()) / 2.0f, 0.0f});
                    }
                }
                const FaceIndex land(world_, 128, [&](std::uint32_t face) { return uses_[face] == Use::Land; });
                bake::ForEachTile(workers, kTile, [&](const Window& core)
                {
                    LookAround(decks, land, core);
                });
                LetNeighborsDecide(decks);
                constexpr float kEnough = 0.26f;
                for (const Deck& deck : decks)
                {
                    constexpr float kLine = 0.004f; // square meters
                    uses_[deck.face] = deck.area < kLine ? Use::Nothing : deck.share > kEnough ? Use::Land : Use::Deck;
                }
            }

            void LookAround(std::vector<Deck>& decks, const FaceIndex& land, const Window& core) const
            {
                std::vector<Deck*> own;
                for (Deck& deck : decks)
                {
                    if (core.Contains(PixelOf(deck.middle.x), PixelOf(deck.middle.y)))
                    {
                        own.push_back(&deck);
                    }
                }
                if (own.empty())
                {
                    return;
                }
                constexpr float kRadii[] = {7.0f, 13.0f, 19.0f};
                constexpr int kDirections = 8;
                const Window window = core.Grown(20, kMapSide);
                Grid<float> tops(window.Width(), window.Height(), -1e9f);
                land.ForEachIn(window, [&](std::uint32_t face)
                {
                    const auto [a, b, c] = world_.At(face);
                    bake::ForEachPixel(a, b, c, 1.0f, window, [&](int x, int y, float z)
                    {
                        float& top = tops.At(x - window.left, y - window.bottom);
                        top = std::max(top, z);
                    });
                });
                const auto topAt = [&](float x, float y)
                { return tops.Near(PixelOf(x) - window.left, PixelOf(y) - window.bottom); };
                for (Deck* deck : own)
                {
                    const Vec3& at = deck->middle;
                    int count = 0;
                    for (const float radius : kRadii)
                    {
                        for (int i = 0; i < kDirections; ++i)
                        {
                            const float angle = static_cast<float>(i) * 2.0f * std::numbers::pi_v<float> / kDirections;
                            const float top = topAt(at.x + radius * std::cos(angle), at.y + radius * std::sin(angle));
                            count += std::fabs(top - at.z) < 2.2f + 0.09f * radius;
                        }
                    }
                    const bool isOnLand =
                        std::fabs(topAt(at.x, at.y) - at.z) < 1.7f || std::fabs(ground_.HeightAt(at) - at.z) < 1.0f;
                    deck->share = std::max(static_cast<float>(count) / (std::size(kRadii) * kDirections), isOnLand ? 0.9f : 0.0f);
                }
            }

            // Neighbors decide together, so a road does not change its mind from one triangle to the next.
            static void LetNeighborsDecide(std::vector<Deck>& decks)
            {
                constexpr float kReach = 17.0f;
                std::vector<Vec3> places;
                std::ranges::transform(decks, std::back_inserter(places), &Deck::middle);
                const bake::PointIndex index(std::move(places));
                for (int round = 0; round < 3; ++round)
                {
                    std::vector<float> shares;
                    for (const Deck& deck : decks)
                    {
                        float sum = 0.0f;
                        float weights = 0.0f;
                        index.ForEachWithin(deck.middle, kReach, [&](std::uint32_t i, float distance)
                        {
                            // Heights count twice.
                            if (std::hypot(distance, 2.0f * (decks[i].middle.z - deck.middle.z)) <= kReach)
                            {
                                const float weight = std::min(decks[i].area, 60.0f) + 0.5f;
                                sum += decks[i].share * weight;
                                weights += weight;
                            }
                        });
                        shares.push_back(sum / weights);
                    }
                    for (std::size_t i = 0; i < decks.size(); ++i)
                    {
                        decks[i].share = shares[i];
                    }
                }
            }

            // The bottom of the sea is not to be seen.
            void LeaveOutDeepOnes(const WaterMap& water, const Workers& workers)
            {
                constexpr float kDeep = 3.0f;
                const FaceIndex land(world_, 128, [&](std::uint32_t face) { return uses_[face] == Use::Land; });
                bake::ForEachTile(workers, kTile, [&](const Window& core)
                {
                    const Grid<float> level = WaterLevelIn(water, core);
                    land.ForEachIn(core, [&](std::uint32_t face)
                    {
                        const Triangle triangle = world_.At(face);
                        const Vec3 middle = triangle.Middle();
                        const int x = PixelOf(middle.x);
                        const int y = PixelOf(middle.y);
                        if (core.Contains(x, y))
                        {
                            const float here = level.At(x - core.left, y - core.bottom);
                            const float top = std::max({triangle.a.z, triangle.b.z, triangle.c.z});
                            if (std::fabs(here) < kSeaLevel && top < here - kDeep)
                            {
                                uses_[face] = Use::Nothing;
                            }
                        }
                    });
                });
            }

            const World& world_;
            const Ground& ground_;
            std::vector<Use> uses_;
        };

        // The places around the coast in a window of the map.
        class Coast
        {
        public:
            Coast(const Window& window, const WaterMap& water, const Mask& pools, const ZoneMap& zones)
                : window_(window), land_(zones.LandIn(window)), level_(WaterLevelIn(water, window)), pools_(Crop(pools, window)),
                  zones_(zones)
            {
            }

            const Grid<std::uint8_t>& Land() const
            {
                return land_;
            }

            // Whether a piece of the ground lies under water, where it is not to be seen. The hillside under a pool stays.
            bool IsUnderWater(const Shape& shape) const
            {
                const std::size_t place = PlaceOf(MiddleOf(shape));
                const float level = level_.Data()[place];
                const float top = std::max({shape[0].z, shape[1].z, shape[2].z});
                return pools_.Data()[place] != 0 ? top < level - 0.25f
                                                 : top < level + 1.3f && (level < kSeaLevel || top > level - 4.0f);
            }

            // What lies before the smooth coast rises out of the water. In towns the coast is made of quays.
            void Raise(Shape& shape) const
            {
                constexpr float kAbove = 0.06f;
                constexpr float kReach = 3.0f;
                constexpr float kTown = 0.45f;
                for (Vec3& corner : shape)
                {
                    const std::size_t place = PlaceOf(corner);
                    const float level = level_.Data()[place];
                    const std::uint8_t land = land_.Data()[place];
                    if (corner.z < level + kAbove && corner.z > level - kReach && land > 110 && land < 252 &&
                        pools_.Data()[place] == 0 && zones_.TownAt(corner.x, corner.y) < kTown)
                    {
                        corner.z = level + kAbove;
                    }
                }
            }

        private:
            std::size_t PlaceOf(const Vec3& point) const
            {
                const int x = std::clamp(PixelOf(point.x) - window_.left, 0, window_.Width() - 1);
                const int y = std::clamp(PixelOf(point.y) - window_.bottom, 0, window_.Height() - 1);
                return static_cast<std::size_t>(y) * window_.Width() + x;
            }

            Window window_;
            Grid<std::uint8_t> land_;
            Grid<float> level_;
            Mask pools_;
            const ZoneMap& zones_;
        };

        // A mesh with a zone for each of its corners.
        struct ZonedMesh
        {
            bake::Mesh mesh;
            std::vector<std::uint8_t> zones;

            void Add(const ZonedMesh& other)
            {
                const auto first = static_cast<std::uint32_t>(mesh.corners.size());
                mesh.corners.insert(mesh.corners.end(), other.mesh.corners.begin(), other.mesh.corners.end());
                zones.insert(zones.end(), other.zones.begin(), other.zones.end());
                for (const std::uint32_t index : other.mesh.indices)
                {
                    mesh.indices.push_back(first + index);
                }
            }
        };

        // The land of one square of the map in one detail.
        struct LandPiece
        {
            ZonedMesh land;
            ZonedMesh skin; // under the land
        };

        // The same, ready for the scene.
        struct Colored
        {
            std::vector<ColoredShape> ground;
            std::vector<ColoredShape> cliffs;
        };

        std::uint32_t ColorOf(const ZonedMesh& zoned, std::size_t triangle)
        {
            return PackColor(palette::kZones[zoned.zones[zoned.mesh.indices[3 * triangle]]]);
        }

        // Level ground takes its light from the picture of the light. That picture would be smeared over a steep face, so
        // those faces get their light into their own colors.
        Colored AddColors(const LandPiece& piece)
        {
            Colored result;
            constexpr float kSteep = 0.60f; // how much a face looks up
            const auto& [mesh, zones] = piece.land;
            std::vector<Vec3> across(mesh.TriangleCount());
            std::vector<Vec3> sums(mesh.corners.size());
            for (std::size_t i = 0; i < across.size(); ++i)
            {
                const auto [a, b, c] = mesh.At(i);
                Vec3 normal = Cross(b - a, c - a);
                normal = normal * ((normal.z < 0.0f ? -1.0f : 1.0f) / (Length(normal) + 1e-9f));
                across[i] = normal;
                if (normal.z < kSteep)
                {
                    for (std::size_t j = 3 * i; j < 3 * i + 3; ++j)
                    {
                        sums[mesh.indices[j]] = sums[mesh.indices[j]] + normal;
                    }
                }
            }
            for (std::size_t i = 0; i < across.size(); ++i)
            {
                const Color color = palette::kZones[zones[mesh.indices[3 * i]]];
                ColoredShape shape{mesh.At(i), {}};
                if (across[i].z >= kSteep)
                {
                    shape.colors.fill(ColorOf(piece.land, i));
                    result.ground.push_back(shape);
                    continue;
                }
                for (std::size_t j = 0; j < 3; ++j)
                {
                    // Between the light of the face and that of the corner, so rocks have soft edges without melting.
                    const Vec3& sum = sums[mesh.indices[3 * i + j]];
                    const Vec3 mixed = sum * (0.5f / (Length(sum) + 1e-9f)) + across[i] * 0.5f;
                    const float length = Length(mixed);
                    const Vec3 normal = length > 0.05f ? mixed * (1.0f / length) : across[i];
                    shape.colors[j] = PackColor(color * Relief(Dot(normal, kLight) / kLight.z));
                }
                result.cliffs.push_back(shape);
            }
            for (std::size_t i = 0; i < piece.skin.mesh.TriangleCount(); ++i)
            {
                ColoredShape shape{piece.skin.mesh.At(i), {}};
                shape.colors.fill(ColorOf(piece.skin, i));
                result.ground.push_back(shape);
            }
            return result;
        }

        // Draws the highest of several shapes into a picture that many threads write to.
        class HeightCanvas
        {
        public:
            HeightCanvas() : heights_(LandHeights::kSide, LandHeights::kSide, LandHeights::kNone)
            {
            }

            void Draw(const bake::Mesh& mesh)
            {
                Window box{LandHeights::kSide, LandHeights::kSide, 0, 0};
                for (const std::uint32_t index : mesh.indices)
                {
                    const int x = PixelOf(mesh.corners[index].x, LandHeights::kCell);
                    const int y = PixelOf(mesh.corners[index].y, LandHeights::kCell);
                    box = {std::min(box.left, x), std::min(box.bottom, y), std::max(box.right, x + 1), std::max(box.top, y + 1)};
                }
                const Window window = box.Grown(0, LandHeights::kSide);
                if (window.Width() <= 0 || window.Height() <= 0)
                {
                    return;
                }
                HeightMap part(window.Width(), window.Height(), LandHeights::kNone);
                for (std::size_t i = 0; i < mesh.TriangleCount(); ++i)
                {
                    const auto [a, b, c] = mesh.At(i);
                    bake::ForEachPixel(a, b, c, LandHeights::kCell, window, [&](int x, int y, float z)
                    {
                        std::int16_t& height = part.At(x - window.left, y - window.bottom);
                        height = std::max(height, PackHeight(z));
                    });
                }
                const std::lock_guard lock(mutex_);
                for (int y = window.bottom; y < window.top; ++y)
                {
                    const std::int16_t* in = part.Row(y - window.bottom);
                    std::int16_t* out = heights_.Row(y) + window.left;
                    for (int x = 0; x < window.Width(); ++x)
                    {
                        out[x] = std::max(out[x], in[x]);
                    }
                }
            }

            HeightMap Take()
            {
                return std::move(heights_);
            }

        private:
            std::mutex mutex_;
            HeightMap heights_;
        };

        // Makes the land of one square of the map.
        class LandTile
        {
        public:
            LandTile(const Window& core, const World& world, const Ground& ground, const std::vector<Use>& uses,
                     const FaceIndex& faces, const WaterMap& water, const Mask& pools, const ZoneMap& zones)
                : core_(core), window_(core.Grown(ZoneCutter::MarginFor(kLongest), kMapSide)), world_(world), ground_(ground),
                  uses_(uses), faces_(faces), zones_(zones), coast_(window_, water, pools, zones)
            {
            }

            // One piece for each detail.
            std::array<LandPiece, map::kDetailCount> Make(HeightCanvas& heights) const
            {
                std::array<LandPiece, map::kDetailCount> result;
                LandPiece& full = result[static_cast<std::size_t>(map::Detail::Full)];
                LandPiece& simple = result[static_cast<std::size_t>(map::Detail::Simple)];
                LandPiece& far = result[static_cast<std::size_t>(map::Detail::Far)];
                std::vector<std::uint8_t> locked;
                {
                    const ZoneCutter cutter = MakeCutter(zones_.FieldsIn(window_), {kLongest, 8.0f, 12.0f, 1.2f, 0.08f});
                    ZonedMesh land = CutLand(cutter, locked);
                    full.land = Simplified(land, 0.18f, locked);
                    heights.Draw(full.land.mesh);
                    simple.land = Simplified(land, 1.1f, locked);

                    // The objects of the game don't fit together everywhere. A second skin a little below the ground closes
                    // the gaps: a rough one everywhere, and a finer one along the coast. It stays above the sea, which
                    // would shine through the gaps otherwise.
                    constexpr int kRough = 12;
                    constexpr int kFine = 3;
                    constexpr float kMostlyDry = 0.97f;
                    const Skin rough = MakeSkin(kRough, kMostlyDry);
                    Skin fine = MakeSkin(kFine, kMostlyDry);
                    fine.LeaveOut(rough);
                    simple.skin = full.skin = MakeSkinMesh(rough, cutter, 2.2f);
                    full.skin.Add(MakeSkinMesh(fine, cutter, 1.0f));
                }
                const ZoneCutter cutter = MakeCutter(zones_.FarFieldsIn(window_), {kLongest, 16.0f, 24.0f, 5.0f, 0.6f});
                ZonedMesh land = CutLand(cutter, locked);
                far.land = Simplified(land, 3.2f, locked);
                far.skin = MakeFarSkin(cutter);
                return result;
            }

        private:
            static constexpr float kLongest = 32.0f; // meters

            ZoneCutter MakeCutter(ZoneFields fields, const CutPrecision& precision) const
            {
                Grid<float> town = zones_.TownIn(window_);
                if (fields.cell == 1)
                {
                    return ZoneCutter(std::move(fields), coast_.Land(), town, precision, core_);
                }
                const Grid<float> shares = bake::Shrink(coast_.Land(), fields.cell);
                Grid<std::uint8_t> land(shares.Width(), shares.Height());
                std::ranges::transform(shares.Data(), shares.Data() + shares.Size(), land.Data(),
                                       [](float share) { return static_cast<std::uint8_t>(share + 0.5f); });
                town = bake::Shrink(town, fields.cell);
                return ZoneCutter(std::move(fields), std::move(land), town, precision, core_);
            }

            ZonedMesh CutLand(const ZoneCutter& cutter, std::vector<std::uint8_t>& locked) const
            {
                constexpr float kLine = 1e-4f; // square meters
                bake::Welder welder;
                std::vector<std::uint64_t> shared; // corners that the triangles of other squares have as well
                ZonedTriangles pieces;
                faces_.ForEachIn(core_, [&](std::uint32_t face)
                {
                    if (uses_[face] != Use::Land)
                    {
                        return;
                    }
                    const auto [a, b, c] = world_.At(face);
                    pieces.shapes.clear();
                    pieces.zones.clear();
                    cutter.Cut({a, b, c}, pieces);
                    for (std::size_t i = 0; i < pieces.shapes.size(); ++i)
                    {
                        Shape& piece = pieces.shapes[i];
                        std::uint8_t zone = pieces.zones[i];
                        if (zone == kUnderWater)
                        {
                            if (coast_.IsUnderWater(piece))
                            {
                                continue;
                            }
                            zone = cutter.ZoneAt(MiddleOf(piece));
                        }
                        coast_.Raise(piece);
                        if (AreaOf(piece) < kLine)
                        {
                            continue;
                        }
                        const Vec3 middle = MiddleOf(piece);
                        if (core_.Contains(PixelOf(middle.x), PixelOf(middle.y)))
                        {
                            welder.Add(piece, zone);
                        }
                        else
                        {
                            for (const Vec3& corner : piece)
                            {
                                if (IsInside(corner))
                                {
                                    shared.push_back(bake::PlaceKey(corner));
                                }
                            }
                        }
                    }
                });
                std::ranges::sort(shared);
                ZonedMesh result{{}, welder.Kinds()};
                result.mesh = welder.Take();
                locked.clear();
                for (const Vec3& corner : result.mesh.corners)
                {
                    locked.push_back(!IsInside(corner) || std::ranges::binary_search(shared, bake::PlaceKey(corner)));
                }
                return result;
            }

            // Leaves the simplified triangles in the mesh too, so it can be simplified further. Its corners stay the same.
            static ZonedMesh Simplified(ZonedMesh& zoned, float error, const std::vector<std::uint8_t>& locked)
            {
                bake::Simplify(zoned.mesh, error, locked);
                ZonedMesh result = zoned;
                bake::DropUnusedCorners(result.mesh, result.zones);
                return result;
            }

            bool IsInside(const Vec3& place) const
            {
                return core_.Contains(PixelOf(place.x), PixelOf(place.y));
            }

            struct Skin
            {
                int step;           // meters
                Mask isDry;         // for each square of the skin
                Grid<float> lowest; // the lowest ground around each corner of the squares

                // Leaves out the squares that another skin with larger squares already covers.
                void LeaveOut(const Skin& other)
                {
                    const int factor = other.step / step;
                    for (int y = 0; y < isDry.Height(); ++y)
                    {
                        for (int x = 0; x < isDry.Width(); ++x)
                        {
                            isDry.At(x, y) &= other.isDry.At(x / factor, y / factor) == 0;
                        }
                    }
                }
            };

            float XOf(const Skin& skin, int x) const
            {
                return kMapStart + static_cast<float>(core_.left + x * skin.step);
            }

            float YOf(const Skin& skin, int y) const
            {
                return kMapStart + static_cast<float>(core_.bottom + y * skin.step);
            }

            Skin MakeSkin(int step, float leastDry) const
            {
                constexpr int kAround = 2;    // meters
                constexpr float kHigh = 9e3f; // where there is no land
                const Window whole = core_.Grown(step + kAround, kMapSide);
                Grid<float> low(whole.Width(), whole.Height());
                for (int y = whole.bottom; y < whole.top; ++y)
                {
                    for (int x = whole.left; x < whole.right; ++x)
                    {
                        low.At(x - whole.left, y - whole.bottom) = IsDry(x, y) ? ground_.HeightAt(x, y) : kHigh;
                    }
                }
                bake::SpreadSmallest(low, kAround);

                const int side = kTile / step;
                Skin skin{step, Mask(side, side), Grid<float>(side + 1, side + 1, kHigh)};
                for (int y = -1; y <= side; ++y)
                {
                    for (int x = -1; x <= side; ++x)
                    {
                        const Window square = Window{core_.left + x * step, core_.bottom + y * step, core_.left + (x + 1) * step,
                                                     core_.bottom + (y + 1) * step}
                                                  .Grown(0, kMapSide);
                        int dry = 0;
                        float lowest = kHigh;
                        for (int py = square.bottom; py < square.top; ++py)
                        {
                            for (int px = square.left; px < square.right; ++px)
                            {
                                lowest = std::min(lowest, low.At(px - whole.left, py - whole.bottom));
                                dry += IsDry(px, py);
                            }
                        }
                        if (x >= 0 && y >= 0 && x < side && y < side)
                        {
                            skin.isDry.At(x, y) = static_cast<float>(dry) > leastDry * static_cast<float>(step * step);
                        }
                        for (int cy = std::max(y, 0); cy <= std::min(y + 1, side); ++cy)
                        {
                            for (int cx = std::max(x, 0); cx <= std::min(x + 1, side); ++cx)
                            {
                                skin.lowest.At(cx, cy) = std::min(skin.lowest.At(cx, cy), lowest);
                            }
                        }
                    }
                }
                return skin;
            }

            bool IsDry(int x, int y) const
            {
                constexpr std::uint8_t kShore = 127;
                return coast_.Land().At(x - window_.left, y - window_.bottom) > kShore;
            }

            // Two triangles for each dry square. `heightOf` gives the height of a corner, from the lowest ground around it.
            template <typename HeightOf>
            ZonedMesh MakeSkinSquares(const Skin& skin, const ZoneCutter& cutter, HeightOf&& heightOf) const
            {
                bake::Welder welder;
                for (int y = 0; y < skin.isDry.Height(); ++y)
                {
                    for (int x = 0; x < skin.isDry.Width(); ++x)
                    {
                        if (skin.isDry.At(x, y) != 0)
                        {
                            const auto corner = [&](int dx, int dy)
                            {
                                return Vec3{kMapStart + static_cast<float>(core_.left + (x + dx) * skin.step),
                                            kMapStart + static_cast<float>(core_.bottom + (y + dy) * skin.step),
                                            heightOf(skin.lowest.At(x + dx, y + dy))};
                            };
                            const Shape first{corner(0, 0), corner(1, 0), corner(1, 1)};
                            const Shape second{corner(0, 0), corner(1, 1), corner(0, 1)};
                            welder.Add(first, cutter.ZoneAt(MiddleOf(first)));
                            welder.Add(second, cutter.ZoneAt(MiddleOf(second)));
                        }
                    }
                }
                ZonedMesh result{{}, welder.Kinds()};
                result.mesh = welder.Take();
                return result;
            }

            ZonedMesh MakeSkinMesh(const Skin& skin, const ZoneCutter& cutter, float error) const
            {
                constexpr float kBelow = 3.6f; // meters
                ZonedMesh result = MakeSkinSquares(skin, cutter, [](float lowest) { return lowest - kBelow; });
                std::vector<std::uint8_t> locked;
                const auto toSquare = [&](float value, int start)
                { return static_cast<int>(std::lround(value - kMapStart) - start) / skin.step; };
                const int side = skin.isDry.Width();
                for (const Vec3& corner : result.mesh.corners)
                {
                    const int x = toSquare(corner.x, core_.left);
                    const int y = toSquare(corner.y, core_.bottom);
                    locked.push_back(x == 0 || y == 0 || x == side || y == side);
                }
                bake::Simplify(result.mesh, error, locked);
                bake::DropUnusedCorners(result.mesh, result.zones);
                for (Vec3& corner : result.mesh.corners)
                {
                    const float lowest = skin.lowest.At(toSquare(corner.x, core_.left), toSquare(corner.y, core_.bottom));
                    if (lowest > -0.5f)
                    {
                        corner.z = std::max(std::min(lowest - 0.25f, std::max(corner.z, 0.1f)), kSeaLevel);
                    }
                }
                return result;
            }

            // Large plates under the ground, for the view of the whole state.
            ZonedMesh MakeFarSkin(const ZoneCutter& cutter) const
            {
                constexpr int kStep = 48;
                constexpr float kMostlyDry = 0.9f;
                constexpr float kBelow = 3.0f;
                return MakeSkinSquares(MakeSkin(kStep, kMostlyDry), cutter, [](float lowest)
                                       { return lowest > -0.5f ? std::max(lowest - kBelow, kSeaLevel) : lowest - kBelow; });
            }

            Window core_;
            Window window_;
            const World& world_;
            const Ground& ground_;
            const std::vector<Use>& uses_;
            const FaceIndex& faces_;
            const ZoneMap& zones_;
            Coast coast_;
        };

        // Bridges and upper streets.
        std::vector<ColoredShape> MakeDecks(const World& world, const std::vector<Use>& uses, const FaceIndex& faces,
                                            const Workers& workers, HeightCanvas& heights)
        {
            constexpr float kError = 0.12f;
            constexpr std::size_t kTiles = kMapSide / kTile;
            std::vector<std::vector<ColoredShape>> results(kTiles * kTiles);
            bake::ForEachTile(workers, kTile, [&](const Window& core)
            {
                const auto isInside = [&core](const Vec3& place) { return core.Contains(PixelOf(place.x), PixelOf(place.y)); };
                bake::Welder welder;
                std::vector<std::uint64_t> shared;
                faces.ForEachIn(core, [&](std::uint32_t face)
                {
                    if (uses[face] != Use::Deck)
                    {
                        return;
                    }
                    const auto [a, b, c] = world.At(face);
                    const Shape shape{a, b, c};
                    if (isInside(MiddleOf(shape)))
                    {
                        welder.Add(shape);
                        return;
                    }
                    for (const Vec3& corner : shape)
                    {
                        shared.push_back(bake::PlaceKey(corner));
                    }
                });
                std::ranges::sort(shared);
                bake::Mesh mesh = welder.Take();
                std::vector<std::uint8_t> locked;
                for (const Vec3& corner : mesh.corners)
                {
                    locked.push_back(!isInside(corner) || std::ranges::binary_search(shared, bake::PlaceKey(corner)));
                }
                bake::Simplify(mesh, kError, locked);
                std::vector<ColoredShape>& result = results[core.bottom / kTile * kTiles + core.left / kTile];
                const std::uint32_t color = PackColor(palette::kDeck);
                for (std::size_t i = 0; i < mesh.TriangleCount(); ++i)
                {
                    result.push_back({mesh.At(i), {color, color, color}});
                }
                heights.Draw(mesh);
            });
            std::vector<ColoredShape> all;
            for (const std::vector<ColoredShape>& result : results)
            {
                all.insert(all.end(), result.begin(), result.end());
            }
            return all;
        }

        // Water above the sea: lakes, pools and what the game models as water.
        std::vector<ColoredShape> MakeLakes(const World& world, const Parts& parts, const WaterMap& water)
        {
            constexpr float kLine = 0.01f; // square meters
            std::vector<ColoredShape> result;
            const std::uint32_t color = PackColor(palette::kLake);
            for (const files::WaterShape& shape : water.Shapes())
            {
                const std::vector<Vec3>& corners = shape.corners;
                if (corners[0].z > kSeaLevel)
                {
                    result.push_back({{corners[0], corners[1], corners[2]}, {color, color, color}});
                    if (corners.size() == 4)
                    {
                        result.push_back({{corners[1], corners[3], corners[2]}, {color, color, color}});
                    }
                }
            }
            for (std::uint32_t face = 0; face < world.faces.size(); ++face)
            {
                if (parts.kinds[face] == Kind::Water)
                {
                    const auto [a, b, c] = world.At(face);
                    if (const Shape shape{a, b, c}; AreaOf(shape) > kLine)
                    {
                        result.push_back({shape, {color, color, color}});
                    }
                }
            }
            return result;
        }
    }

    LandHeights AddLand(const World& world, const Ground& ground, const Parts& parts, const std::vector<std::uint8_t>& plates,
                        const WaterMap& water, const ZoneMap& zones, const Workers& workers, bake::SceneBuilder& scene)
    {
        const std::vector<Use> uses = FaceSorter(world, ground, parts, plates, water, workers).Take();
        const FaceIndex faces(world, 128, [&](std::uint32_t face) { return uses[face] != Use::Nothing; });
        const Mask pools = FindPools(ground, water, workers);

        HeightCanvas landHeights;
        constexpr std::size_t kTiles = kMapSide / kTile;
        std::vector<std::array<LandPiece, map::kDetailCount>> pieces(kTiles * kTiles);
        bake::ForEachTile(workers, kTile, [&](const Window& core)
        {
            const LandTile tile(core, world, ground, uses, faces, water, pools, zones);
            pieces[core.bottom / kTile * kTiles + core.left / kTile] = tile.Make(landHeights);
        });

        HeightCanvas deckHeights;
        const std::vector<ColoredShape> decks = MakeDecks(world, uses, faces, workers, deckHeights);
        const std::vector<ColoredShape> lakes = MakeLakes(world, parts, water);
        for (const map::Detail detail : {map::Detail::Full, map::Detail::Simple, map::Detail::Far})
        {
            for (std::array<LandPiece, map::kDetailCount>& details : pieces)
            {
                LandPiece& piece = details[static_cast<std::size_t>(detail)];
                const Colored colored = AddColors(piece);
                piece = {};
                scene.Add(detail, map::Layer::Ground, colored.ground);
                scene.Add(detail, map::Layer::Cliffs, colored.cliffs);
            }
            scene.Add(detail, map::Layer::Decks, decks);
            scene.Add(detail, map::Layer::Water, lakes);
            scene.Pack(workers);
        }
        return {landHeights.Take(), deckHeights.Take()};
    }
}
