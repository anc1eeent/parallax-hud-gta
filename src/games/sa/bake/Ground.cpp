#include "games/sa/bake/Ground.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <limits>
#include <span>
#include <string_view>
#include <utility>

#include "core/bake/Filters.h"
#include "core/bake/Pattern.h"
#include "core/bake/Regions.h"
#include "core/bake/Sets.h"
#include "games/sa/bake/FaceIndex.h"

namespace parallax::sa::baker
{
    namespace
    {
        // The map is worked on in squares of this many meters. Whatever looks at its neighborhood gets a margin.
        constexpr int kTile = 512;
        constexpr int kTiles = kMapSide / kTile;
        constexpr int kMargin = 64;
        constexpr int kIndexCell = 128;

        // Surfaces at most this far apart, in meters, belong together: a kerb, or a step of a slope.
        constexpr float kStep = 0.6f;
        constexpr float kSteepStep = 2.3f; // for natural ground
        constexpr float kSame = 0.25f;     // two layers of one surface

        // A surface this high above the lowest ground passes over it.
        constexpr float kAbove = 3.5f;

        Window TileWindow(std::size_t tile)
        {
            const int x = static_cast<int>(tile % kTiles) * kTile;
            const int y = static_cast<int>(tile / kTiles) * kTile;
            return {x, y, x + kTile, y + kTile};
        }

        constexpr float kNoSurface = -1e9f;

        // How a face lies: 1 for level ground, 0 for a wall, negative for a ceiling.
        float Upness(const Triangle& triangle)
        {
            const Vec3 across = triangle.Across();
            return across.z / std::max(Length(across), 1e-9f);
        }

        // What the steps below ask about every face.
        enum Trait : std::uint8_t
        {
            kCandidate = 1, // could be ground
            kNatural = 2,
            kCeiling = 4,
            kLevel = 8,
            kChosen = 16, // is ground
        };

        // All surfaces above each other at every pixel of a window.
        class Layers
        {
        public:
            struct Entry
            {
                float z;
                std::uint32_t face; // its place in Faces()
            };

            Layers(const World& world, const FaceIndex& index, const Window& window,
                   const std::vector<std::uint8_t>& traits, std::uint8_t wanted)
                : window_(window), first_(static_cast<std::size_t>(window.Width()) * window.Height() + 1)
            {
                struct Span
                {
                    std::uint32_t place;
                    std::uint32_t count;
                    float z;
                    float slope;
                    std::uint32_t face;
                };
                std::vector<Span> spans;
                index.ForEachIn(window, [&](std::uint32_t face)
                {
                    if ((traits[face] & wanted) == 0)
                    {
                        return;
                    }
                    const auto [a, b, c] = world.At(face);
                    const auto number = static_cast<std::uint32_t>(faces_.size());
                    faces_.push_back(face);
                    bake::ForEachSpan(a, b, c, 1.0f, window, [&](int y, int first, int last, float z, float slope)
                    {
                        const auto place = static_cast<std::uint32_t>(
                            static_cast<std::size_t>(y - window.bottom) * window.Width() + (first - window.left));
                        const auto count = static_cast<std::uint32_t>(last - first + 1);
                        spans.push_back({place, count, z, slope, number});
                        for (std::uint32_t i = 0; i < count; ++i)
                        {
                            ++first_[place + i];
                        }
                    });
                });
                std::uint32_t total = 0;
                for (std::uint32_t& count : first_)
                {
                    const std::uint32_t own = count;
                    count = total;
                    total += own;
                }
                entries_.resize(total);
                std::vector<std::uint32_t> next(first_.begin(), first_.end() - 1);
                for (const Span& span : spans)
                {
                    for (std::uint32_t i = 0; i < span.count; ++i)
                    {
                        entries_[next[span.place + i]++] = {span.z + span.slope * static_cast<float>(i), span.face};
                    }
                }
            }

            // Keeps only some entries.
            template <typename Keep>
            void Filter(Keep&& keep)
            {
                std::uint32_t to = 0;
                std::uint32_t from = 0;
                for (std::size_t pixel = 0; pixel + 1 < first_.size(); ++pixel)
                {
                    const std::uint32_t end = first_[pixel + 1];
                    first_[pixel] = to;
                    for (; from < end; ++from)
                    {
                        if (keep(pixel, from))
                        {
                            entries_[to++] = entries_[from];
                        }
                    }
                }
                first_.back() = to;
                entries_.resize(to);
            }

            const Window& Place() const
            {
                return window_;
            }

            std::size_t PixelCount() const
            {
                return first_.size() - 1;
            }

            std::uint32_t First(std::size_t pixel) const
            {
                return first_[pixel];
            }

            const std::vector<Entry>& Entries() const
            {
                return entries_;
            }

            std::span<const Entry> At(std::size_t pixel) const
            {
                return std::span(entries_).subspan(first_[pixel], first_[pixel + 1] - first_[pixel]);
            }

            const std::vector<std::uint32_t>& Faces() const
            {
                return faces_;
            }

        private:
            Window window_;
            std::vector<std::uint32_t> first_;
            std::vector<Entry> entries_;
            std::vector<std::uint32_t> faces_;
        };

        // A surface that one can walk over from one end to the other.
        struct Part
        {
            std::uint32_t size = 0;    // square meters
            std::uint32_t natural = 0; // how much of it is grass, rock and the like
            std::uint32_t ways = 0;    // how many points of the game's paths lie on it
        };

        // The parts in one tile of the map, before they are joined with the ones in the tiles beside it.
        struct TileParts
        {
            // Where a part reaches the edge of the tile.
            struct EdgeEntry
            {
                std::uint32_t place;
                std::uint32_t part;
                float z;
                bool isNatural;
            };

            // How many pixels of a face belong to a part.
            struct Vote
            {
                std::uint32_t face;
                std::uint32_t part;
                std::uint32_t pixels;
            };

            std::vector<Part> parts;
            std::vector<EdgeEntry> left;
            std::vector<EdgeEntry> right;
            std::vector<EdgeEntry> bottom;
            std::vector<EdgeEntry> top;
            std::vector<Vote> votes;
        };

        bool Touch(float a, bool aIsNatural, float b, bool bIsNatural)
        {
            const float distance = std::fabs(a - b);
            return distance <= kStep || (distance <= kSteepStep && aIsNatural && bIsNatural);
        }

        // Points of paths, sorted into the tiles of the map.
        class Ways
        {
        public:
            explicit Ways(std::vector<Vec3> points)
            {
                tiles_.resize(static_cast<std::size_t>(kTiles) * kTiles);
                for (const Vec3& point : points)
                {
                    const int x = PixelOf(point.x);
                    const int y = PixelOf(point.y);
                    if (x >= 0 && y >= 0 && x < kMapSide && y < kMapSide)
                    {
                        tiles_[static_cast<std::size_t>(y / kTile) * kTiles + x / kTile].push_back(point);
                    }
                }
            }

            const std::vector<Vec3>& In(std::size_t tile) const
            {
                return tiles_[tile];
            }

        private:
            std::vector<std::vector<Vec3>> tiles_;
        };

        // `core` is the tile without the margin of the layers; there must be no surfaces outside of it.
        TileParts FindParts(const Layers& layers, const Window& core, const std::vector<std::uint8_t>& traits,
                            const std::vector<Vec3>& ways)
        {
            const std::vector<Layers::Entry>& entries = layers.Entries();
            const std::vector<std::uint32_t>& faces = layers.Faces();
            const auto isNatural = [&](std::uint32_t entry) { return (traits[faces[entries[entry].face]] & kNatural) != 0; };
            const Window& window = layers.Place();
            const int width = window.Width();
            bake::Sets sets(entries.size());
            for (std::size_t pixel = 0; pixel < layers.PixelCount(); ++pixel)
            {
                const std::uint32_t begin = layers.First(pixel);
                const std::uint32_t end = layers.First(pixel + 1);
                const auto joinWith = [&](std::size_t other)
                {
                    for (std::uint32_t i = begin; i < end; ++i)
                    {
                        for (std::uint32_t j = layers.First(other); j < layers.First(other + 1); ++j)
                        {
                            if (Touch(entries[i].z, isNatural(i), entries[j].z, isNatural(j)))
                            {
                                sets.Join(i, j);
                            }
                        }
                    }
                };
                if (static_cast<int>(pixel % width) + 1 < width)
                {
                    joinWith(pixel + 1);
                }
                if (pixel + width < layers.PixelCount())
                {
                    joinWith(pixel + width);
                }
                for (std::uint32_t i = begin; i < end; ++i)
                {
                    for (std::uint32_t j = i + 1; j < end; ++j)
                    {
                        if (std::fabs(entries[i].z - entries[j].z) < kSame)
                        {
                            sets.Join(i, j);
                        }
                    }
                }
            }

            TileParts result;
            result.parts.resize(sets.Number());
            // Most faces belong to one part, so its pixels are counted in one place, and only the others need a list.
            constexpr std::uint32_t kNone = ~0u;
            std::vector<TileParts::Vote> first(faces.size(), {0, kNone, 0});
            std::vector<TileParts::Vote> others;
            for (std::uint32_t i = 0; i < entries.size(); ++i)
            {
                const std::uint32_t number = sets.Group(i);
                Part& part = result.parts[number];
                ++part.size;
                part.natural += isNatural(i) ? 1 : 0;
                TileParts::Vote& vote = first[entries[i].face];
                if (vote.part == kNone)
                {
                    vote = {faces[entries[i].face], number, 1};
                }
                else if (vote.part == number)
                {
                    ++vote.pixels;
                }
                else if (!others.empty() && others.back().face == vote.face && others.back().part == number)
                {
                    ++others.back().pixels;
                }
                else
                {
                    others.push_back({vote.face, number, 1});
                }
            }
            std::ranges::copy_if(first, std::back_inserter(result.votes),
                                 [](const TileParts::Vote& vote) { return vote.part != kNone; });
            result.votes.insert(result.votes.end(), others.begin(), others.end());

            for (const Vec3& way : ways)
            {
                constexpr float kNear = 1.5f;
                const std::size_t pixel = static_cast<std::size_t>(PixelOf(way.y) - window.bottom) * width +
                                          static_cast<std::size_t>(PixelOf(way.x) - window.left);
                std::uint32_t best = kNone;
                float distance = kNear;
                for (std::uint32_t i = layers.First(pixel); i < layers.First(pixel + 1); ++i)
                {
                    if (std::fabs(entries[i].z - way.z) < distance)
                    {
                        distance = std::fabs(entries[i].z - way.z);
                        best = i;
                    }
                }
                if (best != kNone)
                {
                    ++result.parts[sets.Group(best)].ways;
                }
            }

            const auto collect = [&](std::vector<TileParts::EdgeEntry>& edge, int place, int x, int y)
            {
                const std::size_t pixel = static_cast<std::size_t>(y) * width + x;
                for (std::uint32_t i = layers.First(pixel); i < layers.First(pixel + 1); ++i)
                {
                    edge.push_back({static_cast<std::uint32_t>(place), sets.Group(i), entries[i].z, isNatural(i)});
                }
            };
            const int left = core.left - window.left;
            const int bottom = core.bottom - window.bottom;
            for (int i = 0; i < kTile; ++i)
            {
                collect(result.left, i, left, bottom + i);
                collect(result.right, i, left + kTile - 1, bottom + i);
                collect(result.bottom, i, left + i, bottom);
                collect(result.top, i, left + i, bottom + kTile - 1);
            }
            return result;
        }

        // The parts of the whole map.
        class MapParts
        {
        public:
            explicit MapParts(const std::vector<TileParts>& tiles) : first_(tiles.size() + 1), sets_(CountParts(tiles))
            {
                std::uint32_t count = 0;
                for (std::size_t i = 0; i < tiles.size(); ++i)
                {
                    first_[i] = count;
                    count += static_cast<std::uint32_t>(tiles[i].parts.size());
                }
                for (std::size_t i = 0; i < tiles.size(); ++i)
                {
                    if (i % kTiles + 1 < kTiles)
                    {
                        Join(tiles[i].right, first_[i], tiles[i + 1].left, first_[i + 1]);
                    }
                    if (i + kTiles < tiles.size())
                    {
                        Join(tiles[i].top, first_[i], tiles[i + kTiles].bottom, first_[i + kTiles]);
                    }
                }
                parts_.resize(sets_.Number());
                for (std::size_t i = 0; i < tiles.size(); ++i)
                {
                    for (std::uint32_t j = 0; j < tiles[i].parts.size(); ++j)
                    {
                        Part& part = parts_[sets_.Group(first_[i] + j)];
                        part.size += tiles[i].parts[j].size;
                        part.natural += tiles[i].parts[j].natural;
                        part.ways += tiles[i].parts[j].ways;
                    }
                }
            }

            const Part& Whole(std::size_t tile, std::uint32_t part) const
            {
                return parts_[sets_.Group(first_[tile] + part)];
            }

        private:
            static std::size_t CountParts(const std::vector<TileParts>& tiles)
            {
                std::size_t count = 0;
                for (const TileParts& tile : tiles)
                {
                    count += tile.parts.size();
                }
                return count;
            }

            void Join(const std::vector<TileParts::EdgeEntry>& a, std::uint32_t firstA,
                      const std::vector<TileParts::EdgeEntry>& b, std::uint32_t firstB)
            {
                std::size_t start = 0;
                for (const TileParts::EdgeEntry& entry : a)
                {
                    while (start < b.size() && b[start].place < entry.place)
                    {
                        ++start;
                    }
                    for (std::size_t i = start; i < b.size() && b[i].place == entry.place; ++i)
                    {
                        if (Touch(entry.z, entry.isNatural, b[i].z, b[i].isNatural))
                        {
                            sets_.Join(firstA + entry.part, firstB + b[i].part);
                        }
                    }
                }
            }

            std::vector<std::uint32_t> first_;
            bake::Sets sets_;
            std::vector<Part> parts_;
        };

        // The number of pixels of a face, and how many of them speak for something.
        struct Count
        {
            std::uint32_t all = 0;
            std::uint32_t yes = 0;

            bool Majority() const
            {
                return all > 0 && 2 * yes > all;
            }
        };

        // Car parks on several levels: the game has paths on all of them, but seen from above they are houses.
        bool IsGarage(std::string_view model)
        {
            static const bake::Pattern garages(
                R"(aircarpark|carimp|multicarpark|multustor|shamcprkin|mallcarpark|airprtcrprk|venetiancpark|bballcpark|)"
                R"(pinkcarpark|carspaces_sfe|airport_0[29]_sfse$)");
            return garages.IsIn(model);
        }

        // The steps from the triangles to the ground.
        class GroundFinder
        {
        public:
            GroundFinder(const World& world, const WaterMap& water, const Workers& workers)
                : world_(world), water_(water), workers_(workers), traits_(FindTraits()),
                  index_(world, kIndexCell, [this](std::uint32_t face) { return (traits_[face] & (kCandidate | kCeiling)) != 0; })
            {
                ground_.faces.assign(world.faces.size(), 0);
            }

            Ground Find(const files::RoadNetwork& roads, const std::vector<std::vector<Vec3>>& tracks)
            {
                std::vector<Vec3> ways = roads.footpaths;
                for (const files::RoadNode& node : roads.nodes)
                {
                    ways.push_back(node.position);
                }
                FindReachable(Ways(ways));
                for (const std::vector<Vec3>& track : tracks)
                {
                    // The points of a railway are far apart, so there are some more between them.
                    constexpr int kSteps = 4;
                    for (std::size_t i = 0; i + 1 < track.size(); ++i)
                    {
                        for (int step = 0; step < kSteps; ++step)
                        {
                            ways.push_back(track[i] + (track[i + 1] - track[i]) * (static_cast<float>(step) / kSteps));
                        }
                    }
                }
                LeaveOutRoofs(Ways(ways));
                MakePictures();
                FindLand();
                FillGaps();
                return std::move(ground_);
            }

        private:
            std::vector<std::uint8_t> FindTraits() const
            {
                // An object that is mostly walls and has hardly any soil is a house, even where its walls lie flat.
                struct Areas
                {
                    float level = 0.0f;
                    float soil = 0.0f;
                };
                std::vector<Areas> areas(world_.objects.size());
                std::vector<std::uint8_t> traits(world_.faces.size());
                workers_.ForEach(world_.objects.size(), [&](std::size_t i)
                {
                    const WorldObject& object = world_.objects[i];
                    for (std::uint32_t face = object.firstFace; face < object.firstFace + object.faceCount; ++face)
                    {
                        const Vec3 across = world_.At(face).Across();
                        const float length = std::max(Length(across), 1e-9f);
                        if (across.z / length > 0.5f)
                        {
                            const Surface surface = SurfaceAt(face);
                            areas[i].level += length;
                            const bool isSoil = surface != Surface::Wall && surface != Surface::Roof &&
                                                surface != Surface::Nothing && surface != Surface::Water;
                            areas[i].soil += isSoil ? length : 0.0f;
                        }
                    }
                    const bool isHouse = areas[i].soil < 0.3f * areas[i].level;
                    for (std::uint32_t face = object.firstFace; face < object.firstFace + object.faceCount; ++face)
                    {
                        const Surface surface = SurfaceAt(face);
                        const float up = Upness(world_.At(face));
                        std::uint8_t trait = 0;
                        const bool isWall = surface == Surface::Wall && (isHouse || up < 0.8f);
                        if (up > 0.35f && !isWall && surface != Surface::Nothing && surface != Surface::Roof &&
                            surface != Surface::Water)
                        {
                            trait |= kCandidate;
                        }
                        if (IsNatural(surface))
                        {
                            trait |= kNatural;
                        }
                        else if (up < -0.3f && surface != Surface::Nothing)
                        {
                            trait |= kCeiling;
                        }
                        if (up > 0.5f)
                        {
                            trait |= kLevel;
                        }
                        traits[face] = trait;
                    }
                });
                return traits;
            }

            Surface SurfaceAt(std::uint32_t face) const
            {
                const WorldTexture& texture = world_.TextureAt(face);
                return texture.hasHoles && texture.surface != Surface::Water ? Surface::Nothing : texture.surface;
            }

            // Calls job(tile, window) for all tiles of the map.
            template <typename Job>
            void ForEachTile(Job&& job) const
            {
                workers_.ForEach(static_cast<std::size_t>(kTiles) * kTiles,
                                 [&](std::size_t tile) { job(tile, TileWindow(tile)); });
            }

            // Step 1: what one can walk to from the paths of the game, and large pieces of nature.
            void FindReachable(const Ways& ways)
            {
                std::vector<TileParts> tiles(static_cast<std::size_t>(kTiles) * kTiles);
                ForEachTile([&](std::size_t tile, const Window& window)
                {
                    tiles[tile] = FindParts(Layers(world_, index_, window, traits_, kCandidate), window, traits_, ways.In(tile));
                });

                const MapParts parts(tiles);
                std::vector<Count> counts(world_.faces.size());
                for (std::size_t tile = 0; tile < tiles.size(); ++tile)
                {
                    for (const TileParts::Vote& vote : tiles[tile].votes)
                    {
                        const Part& part = parts.Whole(tile, vote.part);
                        const float natural = static_cast<float>(part.natural) / static_cast<float>(part.size);
                        const bool isGround = (part.ways >= 2 && part.size > 150) || (natural > 0.6f && part.size > 1500) ||
                                              (natural > 0.9f && part.size > 400);
                        counts[vote.face].all += vote.pixels;
                        counts[vote.face].yes += isGround ? vote.pixels : 0;
                    }
                }
                hasPixels_.resize(world_.faces.size());
                for (std::size_t face = 0; face < counts.size(); ++face)
                {
                    hasPixels_[face] = counts[face].all > 0;
                    ground_.faces[face] = counts[face].Majority() ? Ground::kGround : 0;
                }
            }

            // Objects that are mostly ground. Their other level parts, such as sunken squares, are ground too.
            std::vector<std::uint8_t> FindGroundObjects() const
            {
                std::vector<std::uint8_t> result(world_.objects.size());
                workers_.ForEach(world_.objects.size(), [&](std::size_t i)
                {
                    const WorldObject& object = world_.objects[i];
                    float ground = 0.0f;
                    float level = 0.0f;
                    float house = 0.0f;
                    for (std::uint32_t face = object.firstFace; face < object.firstFace + object.faceCount; ++face)
                    {
                        const Surface surface = SurfaceAt(face);
                        const float area = Length(world_.At(face).Across()) / 2.0f;
                        house += surface == Surface::Wall || surface == Surface::Roof ? area : 0.0f;
                        if ((traits_[face] & kLevel) != 0 && surface != Surface::Nothing && surface != Surface::Roof &&
                            surface != Surface::Water)
                        {
                            level += area;
                            ground += (ground_.faces[face] & Ground::kGround) != 0 ? area : 0.0f;
                        }
                    }
                    result[i] = ground > 0.55f * level && ground > 0.8f * house && level > 200.0f;
                });
                return result;
            }

            // Step 2: more ground in objects that mostly are ground, but no raised plates without a way to them: those
            // are roofs.
            void LeaveOutRoofs(const Ways& ways)
            {
                const std::vector<std::uint8_t> groundObjects = FindGroundObjects();
                std::vector<std::uint8_t> garages(world_.objects.size());
                std::ranges::transform(world_.objects, garages.begin(),
                                       [](const WorldObject& object) { return IsGarage(object.name); });

                struct Result
                {
                    TileParts raised;
                    std::vector<std::uint32_t> faces;
                    std::vector<Count> ground;         // how many pixels of these faces are ground
                    std::vector<std::uint32_t> garage; // and how many are upper levels of a garage
                    std::vector<std::uint32_t> tiny;   // faces without a pixel that lie on the ground
                };
                std::vector<Result> results(static_cast<std::size_t>(kTiles) * kTiles);
                ForEachTile([&](std::size_t tile, const Window& core)
                {
                    Result& result = results[tile];
                    const Window window = core.Grown(kMargin, kMapSide);
                    Layers layers(world_, index_, window, traits_, kCandidate);
                    const std::vector<Layers::Entry>& entries = layers.Entries();
                    const auto lowest = [&](const std::vector<std::uint8_t>& isGround, Mask& known)
                    {
                        Grid<float> heights(window.Width(), window.Height(), std::numeric_limits<float>::max());
                        for (std::size_t pixel = 0; pixel < layers.PixelCount(); ++pixel)
                        {
                            for (std::uint32_t i = layers.First(pixel); i < layers.First(pixel + 1); ++i)
                            {
                                if (isGround[i])
                                {
                                    heights.Data()[pixel] = std::min(heights.Data()[pixel], entries[i].z);
                                    known.Data()[pixel] = 1;
                                }
                            }
                        }
                        return heights;
                    };

                    std::vector<std::uint8_t> isGround(entries.size());
                    for (std::size_t i = 0; i < entries.size(); ++i)
                    {
                        isGround[i] = ground_.faces[layers.Faces()[entries[i].face]] & Ground::kGround;
                    }
                    Mask known(window.Width(), window.Height());
                    Grid<float> base = lowest(isGround, known);
                    bake::SpreadValues(base, known);
                    for (std::size_t pixel = 0; pixel < layers.PixelCount(); ++pixel)
                    {
                        for (std::uint32_t i = layers.First(pixel); i < layers.First(pixel + 1); ++i)
                        {
                            const std::uint32_t face = layers.Faces()[entries[i].face];
                            if (!isGround[i] && groundObjects[world_.objectOf[face]] && (traits_[face] & kLevel) != 0 &&
                                entries[i].z - base.Data()[pixel] < 3.0f && SurfaceAt(face) != Surface::Wall)
                            {
                                isGround[i] = 1;
                            }
                        }
                    }
                    base = lowest(isGround, known);

                    result.faces = layers.Faces();
                    result.ground.resize(result.faces.size());
                    result.garage.resize(result.faces.size());
                    std::vector<std::uint8_t> isRaised(entries.size());
                    for (std::size_t pixel = 0; pixel < layers.PixelCount(); ++pixel)
                    {
                        const int x = window.left + static_cast<int>(pixel % window.Width());
                        const int y = window.bottom + static_cast<int>(pixel / window.Width());
                        if (!core.Contains(x, y))
                        {
                            continue;
                        }
                        for (std::uint32_t i = layers.First(pixel); i < layers.First(pixel + 1); ++i)
                        {
                            const std::uint32_t number = entries[i].face;
                            const float height = isGround[i] ? entries[i].z - base.Data()[pixel] : 0.0f;
                            const bool isUpper = height > 2.6f && garages[world_.objectOf[result.faces[number]]];
                            ++result.ground[number].all;
                            result.ground[number].yes += isGround[i];
                            result.garage[number] += isUpper;
                            isRaised[i] = height > kAbove;
                        }
                    }

                    // Faces too small for a pixel follow the ground beside them.
                    bake::SpreadValues(base, known);
                    for (const std::uint32_t face : result.faces)
                    {
                        const Triangle triangle = world_.At(face);
                        const Vec3 middle = triangle.Middle();
                        const int x = PixelOf(middle.x);
                        const int y = PixelOf(middle.y);
                        if (!hasPixels_[face] && core.Contains(x, y) && Upness(triangle) > 0.6f &&
                            std::fabs(middle.z - base.At(x - window.left, y - window.bottom)) < 0.7f)
                        {
                            result.tiny.push_back(face);
                        }
                    }

                    layers.Filter([&](std::size_t, std::uint32_t i) { return isRaised[i] != 0; });
                    result.raised = FindParts(layers, core, traits_, ways.In(tile));
                });

                std::vector<TileParts> raised(results.size());
                for (std::size_t tile = 0; tile < results.size(); ++tile)
                {
                    raised[tile] = std::move(results[tile].raised);
                }
                const MapParts parts(raised);
                std::vector<Count> ground(world_.faces.size());
                std::vector<std::uint32_t> roof(world_.faces.size());
                for (std::size_t tile = 0; tile < results.size(); ++tile)
                {
                    const Result& result = results[tile];
                    for (std::size_t i = 0; i < result.faces.size(); ++i)
                    {
                        ground[result.faces[i]].all += result.ground[i].all;
                        ground[result.faces[i]].yes += result.ground[i].yes;
                        roof[result.faces[i]] += result.garage[i];
                    }
                    for (const TileParts::Vote& vote : raised[tile].votes)
                    {
                        const Part& part = parts.Whole(tile, vote.part);
                        const bool isRoof = part.ways == 0 && 2 * part.natural < part.size;
                        // All upper levels of a garage already count.
                        const bool isGarage = garages[world_.objectOf[vote.face]] != 0;
                        roof[vote.face] += isRoof && !isGarage ? vote.pixels : 0;
                    }
                }
                for (std::size_t face = 0; face < ground.size(); ++face)
                {
                    const bool isRoof = 2 * roof[face] > ground[face].all;
                    ground_.faces[face] = ground[face].Majority() && !isRoof ? Ground::kGround : 0;
                }
                for (const Result& result : results)
                {
                    for (const std::uint32_t face : result.tiny)
                    {
                        ground_.faces[face] = Ground::kGround;
                    }
                }
            }

            // What is known about a square meter of the map before all is put together, in place of Ground::land.
            enum Flag : std::uint8_t
            {
                kLand = 1,
                kKnown = 2,       // there is a surface
                kRaisedWater = 4, // a lake or a pool above the sea
            };

            // Step 3: pictures of the land from above, without the bridges that pass over it.
            void MakePictures()
            {
                for (std::size_t face = 0; face < traits_.size(); ++face)
                {
                    traits_[face] |= ground_.faces[face] != 0 ? kChosen : 0;
                }
                std::vector<Cover> covers(world_.textures.size());
                std::ranges::transform(world_.textures, covers.begin(), CoverOf);
                ground_.heights = HeightMap(kMapSide, kMapSide);
                ground_.land = Grid<std::uint8_t>(kMapSide, kMapSide);
                ground_.cover = Grid<std::uint8_t>(kMapSide, kMapSide);

                struct Result
                {
                    std::vector<std::uint32_t> faces;
                    std::vector<Count> raised;
                    std::vector<std::uint32_t> tiny; // faces without a pixel that belong to a deck
                };
                std::vector<Result> results(static_cast<std::size_t>(kTiles) * kTiles);
                ForEachTile([&](std::size_t tile, const Window& core)
                {
                    const Window window = core.Grown(kMargin, kMapSide);
                    const Layers layers(world_, index_, window, traits_, kChosen);
                    const Grid<float> water = water_.Draw(window);
                    const Mask bridges = FindBridgesOverWater(layers, water);

                    Result& result = results[tile];
                    result.faces = layers.Faces();
                    result.raised.resize(result.faces.size());
                    Grid<float> decks(window.Width(), window.Height(), kNoSurface);
                    Grid<float> tops(window.Width(), window.Height(), kNoSurface);
                    for (std::size_t pixel = 0; pixel < layers.PixelCount(); ++pixel)
                    {
                        const std::span<const Layers::Entry> here = layers.At(pixel);
                        const float level = water.Data()[pixel];
                        const int x = window.left + static_cast<int>(pixel % window.Width());
                        const int y = window.bottom + static_cast<int>(pixel / window.Width());
                        const bool isInside = core.Contains(x, y);
                        float lowest = std::numeric_limits<float>::max();
                        for (const Layers::Entry& entry : here)
                        {
                            lowest = std::min(lowest, entry.z);
                        }
                        std::uint32_t face = 0;
                        float& top = tops.Data()[pixel];
                        for (const Layers::Entry& entry : here)
                        {
                            const bool isDeck = (traits_[result.faces[entry.face]] & kNatural) == 0 &&
                                                (entry.z > lowest + kAbove || bridges.Data()[pixel] != 0);
                            if (isInside)
                            {
                                ++result.raised[entry.face].all;
                                result.raised[entry.face].yes += isDeck;
                            }
                            if (isDeck)
                            {
                                decks.Data()[pixel] = std::max(decks.Data()[pixel], entry.z);
                            }
                            else if (entry.z >= top)
                            {
                                top = entry.z;
                                face = result.faces[entry.face];
                            }
                        }
                        if (!isInside)
                        {
                            continue;
                        }
                        // Nothing at all lies far out, beyond the last islands.
                        constexpr int kEdge = kMapSide / 2 - 2990;
                        const bool isEdge = std::min({x, y, kMapSide - 1 - x, kMapSide - 1 - y}) < kEdge;
                        const bool isKnown = top != kNoSurface;
                        const bool isLand = isKnown ? top > level + 0.02f : level == kNoWater && !isEdge;
                        ground_.heights.At(x, y) = PackHeight(isKnown ? top : level == kNoWater ? 0.0f : level);
                        ground_.land.At(x, y) = static_cast<std::uint8_t>((isLand ? kLand : 0) | (isKnown ? kKnown : 0) |
                                                                          (level > 0.05f ? kRaisedWater : 0));
                        const bool isVisible = isKnown && top >= level - 0.3f;
                        ground_.cover.At(x, y) =
                            static_cast<std::uint8_t>(isVisible ? covers[world_.textureOf[face]] : Cover::Unknown);
                    }

                    // Faces too small for a pixel join the deck around them.
                    for (const std::uint32_t face : result.faces)
                    {
                        const Vec3 middle = world_.At(face).Middle();
                        const int x = PixelOf(middle.x);
                        const int y = PixelOf(middle.y);
                        if (!hasPixels_[face] && core.Contains(x, y) && (traits_[face] & kNatural) == 0)
                        {
                            const float toDeck = std::fabs(middle.z - decks.At(x - window.left, y - window.bottom));
                            const float toLand = std::fabs(middle.z - tops.At(x - window.left, y - window.bottom));
                            if (toDeck < toLand && toDeck < 1.5f)
                            {
                                result.tiny.push_back(face);
                            }
                        }
                    }
                });

                std::vector<Count> raised(world_.faces.size());
                for (const Result& result : results)
                {
                    for (std::size_t i = 0; i < result.faces.size(); ++i)
                    {
                        raised[result.faces[i]].all += result.raised[i].all;
                        raised[result.faces[i]].yes += result.raised[i].yes;
                    }
                }
                for (std::size_t face = 0; face < raised.size(); ++face)
                {
                    ground_.faces[face] |= raised[face].Majority() ? Ground::kDeck : 0;
                }
                for (const Result& result : results)
                {
                    for (const std::uint32_t face : result.tiny)
                    {
                        ground_.faces[face] |= Ground::kDeck;
                    }
                }
            }

            // A bridge or a pier is no land, although there is no ground below it: one can see its lower side.
            Mask FindBridgesOverWater(const Layers& layers, const Grid<float>& water) const
            {
                constexpr float kDeepest = 14.0f;
                constexpr std::uint32_t kLeast = 40; // square meters
                constexpr int kGap = 3;
                const Window& window = layers.Place();
                const Layers ceilings(world_, index_, window, traits_, kCeiling);
                Mask above(window.Width(), window.Height());
                Mask covered(window.Width(), window.Height());
                for (std::size_t pixel = 0; pixel < layers.PixelCount(); ++pixel)
                {
                    const Layers::Entry* lowest = nullptr;
                    for (const Layers::Entry& entry : layers.At(pixel))
                    {
                        lowest = lowest == nullptr || entry.z < lowest->z ? &entry : lowest;
                    }
                    const float level = water.Data()[pixel];
                    if (lowest == nullptr || level == kNoWater || lowest->z <= level + 1.2f ||
                        (traits_[layers.Faces()[lowest->face]] & kNatural) != 0)
                    {
                        continue;
                    }
                    above.Data()[pixel] = 1;
                    covered.Data()[pixel] = std::ranges::any_of(ceilings.At(pixel), [&](const Layers::Entry& entry)
                    { return entry.z < lowest->z - 0.1f && entry.z > lowest->z - kDeepest; });
                }
                const bake::Regions regions(covered, false);
                Mask bridges(window.Width(), window.Height());
                for (const bake::Regions::Run& run : regions.Runs())
                {
                    const bake::Regions::Region& region = regions.All()[run.region];
                    if (region.value != 0 && region.area > kLeast)
                    {
                        std::fill(bridges.Row(run.row) + run.first, bridges.Row(run.row) + run.last + 1, std::uint8_t{1});
                    }
                }
                bake::SpreadLargest(bridges, kGap);
                bake::SpreadSmallest(bridges, kGap);
                for (std::size_t pixel = 0; pixel < bridges.Size(); ++pixel)
                {
                    bridges.Data()[pixel] &= above.Data()[pixel];
                }
                return bridges;
            }

            // Changes the pixels of all regions of land or of water for which change(region, runs) is true.
            template <typename Change>
            void ChangeRegions(bool land, Change&& change)
            {
                Grid<std::uint8_t>& flags = ground_.land;
                Grid<std::uint8_t> isLand(kMapSide, kMapSide);
                for (std::size_t i = 0; i < flags.Size(); ++i)
                {
                    isLand.Data()[i] = flags.Data()[i] & kLand;
                }
                const bake::Regions regions(isLand, false);
                std::vector<bool> chosen(regions.All().size());
                change(regions, chosen);
                for (const bake::Regions::Run& run : regions.Runs())
                {
                    if (chosen[run.region] && (regions.All()[run.region].value != 0) == land)
                    {
                        for (int x = run.first; x <= run.last; ++x)
                        {
                            flags.At(x, run.row) ^= kLand;
                        }
                    }
                }
            }

            // Step 4: small holes in the land are no water, and neither are cliffs too steep to be seen from above.
            void FindLand()
            {
                const Grid<std::uint8_t>& flags = ground_.land;
                using Regions = bake::Regions;
                ChangeRegions(false, [&](const Regions& regions, std::vector<bool>& chosen)
                {
                    constexpr std::uint32_t kSmall = 700;
                    std::vector<std::uint32_t> raised(chosen.size());
                    for (const Regions::Run& run : regions.Runs())
                    {
                        if (regions.All()[run.region].area < kSmall)
                        {
                            for (int x = run.first; x <= run.last; ++x)
                            {
                                raised[run.region] += (flags.At(x, run.row) & kRaisedWater) != 0;
                            }
                        }
                    }
                    for (std::size_t i = 0; i < chosen.size(); ++i)
                    {
                        const auto area = regions.All()[i].area;
                        chosen[i] = area < kSmall && static_cast<float>(raised[i]) <= 0.3f * static_cast<float>(area);
                    }
                });
                ChangeRegions(false, [&](const Regions& regions, std::vector<bool>& chosen)
                {
                    constexpr std::uint32_t kLargest = 60000;
                    constexpr float kHigher = 2.5f; // than the water
                    constexpr float kUnknown = std::numeric_limits<float>::max();
                    std::vector<float> lowestLand(chosen.size(), kUnknown);
                    std::vector<float> water(chosen.size(), 0.0f);
                    for (const Regions::Run& run : regions.Runs())
                    {
                        const Regions::Region& region = regions.All()[run.region];
                        if (region.value != 0 || region.area >= kLargest)
                        {
                            continue;
                        }
                        for (int x = run.first; x <= run.last; ++x)
                        {
                            if ((flags.At(x, run.row) & kRaisedWater) != 0)
                            {
                                water[run.region] = std::max(water[run.region], water_.At(x, run.row));
                            }
                            lowestLand[run.region] = std::min(lowestLand[run.region], LowestLandBeside(x, run.row));
                        }
                    }
                    for (std::size_t i = 0; i < chosen.size(); ++i)
                    {
                        chosen[i] = lowestLand[i] != kUnknown && lowestLand[i] > water[i] + kHigher;
                    }
                });
                ChangeRegions(true, [&](const Regions& regions, std::vector<bool>& chosen)
                {
                    constexpr std::uint32_t kTiny = 12;
                    std::ranges::transform(regions.All(), chosen.begin(),
                                           [](const Regions::Region& region) { return region.area < kTiny; });
                });
            }

            // The height of the lowest land close to a pixel of water at the shore, or a very large number.
            float LowestLandBeside(int x, int y) const
            {
                const auto lowest = [&](int reach)
                {
                    float height = std::numeric_limits<float>::max();
                    for (int ny = std::max(0, y - reach); ny <= std::min(kMapSide - 1, y + reach); ++ny)
                    {
                        for (int nx = std::max(0, x - reach); nx <= std::min(kMapSide - 1, x + reach); ++nx)
                        {
                            const std::uint8_t flags = ground_.land.At(nx, ny);
                            if ((flags & kLand) != 0)
                            {
                                // Land without a surface has no height, but it makes this pixel a shore.
                                height = std::min(height, (flags & kKnown) != 0 ? ground_.heights.At(nx, ny) * kHeightStep
                                                                                : 1e9f);
                            }
                        }
                    }
                    return height;
                };
                if (lowest(1) == std::numeric_limits<float>::max())
                {
                    return std::numeric_limits<float>::max();
                }
                const float height = lowest(2);
                return height < 1e8f ? height : std::numeric_limits<float>::max();
            }

            // Step 5: land without a surface of its own, such as the places below houses, has the height of the land
            // beside it.
            void FillGaps()
            {
                ForEachTile([&](std::size_t, const Window& core)
                {
                    const Window window = core.Grown(kMargin, kMapSide);
                    Grid<float> heights(window.Width(), window.Height());
                    Mask known(window.Width(), window.Height());
                    for (int y = window.bottom; y < window.top; ++y)
                    {
                        for (int x = window.left; x < window.right; ++x)
                        {
                            const bool isKnown = (ground_.land.At(x, y) & kKnown) != 0;
                            known.At(x - window.left, y - window.bottom) = isKnown;
                            // The others may be changing right now.
                            heights.At(x - window.left, y - window.bottom) = isKnown ? ground_.heights.At(x, y) : 0.0f;
                        }
                    }
                    bake::SpreadValues(heights, known);
                    const Grid<float> water = water_.Draw(core);
                    for (int y = core.bottom; y < core.top; ++y)
                    {
                        for (int x = core.left; x < core.right; ++x)
                        {
                            const std::uint8_t flags = ground_.land.At(x, y);
                            const bool isWater = (flags & kLand) == 0 && water.At(x - core.left, y - core.bottom) != kNoWater;
                            if ((flags & kKnown) == 0 && !isWater)
                            {
                                ground_.heights.At(x, y) = static_cast<std::int16_t>(
                                    heights.At(x - window.left, y - window.bottom));
                            }
                        }
                    }
                });
                for (std::size_t i = 0; i < ground_.land.Size(); ++i)
                {
                    ground_.land.Data()[i] &= kLand;
                }
            }

            const World& world_;
            const WaterMap& water_;
            const Workers& workers_;
            std::vector<std::uint8_t> traits_;
            FaceIndex index_;
            std::vector<std::uint8_t> hasPixels_;
            Ground ground_;
        };
    }

    Cover CoverOf(const WorldTexture& texture)
    {
        // How much greener than the other colors, and how much redder than blue, in percent of the brightness.
        const float brightness = (texture.red + texture.green + texture.blue) / 3.0f + 1.0f;
        const float greener = (texture.green - (texture.red + texture.blue) / 2.0f) / brightness * 100.0f;
        const float redder = (texture.red - texture.blue) / brightness * 100.0f;
        switch (texture.surface)
        {
        case Surface::Grass:
            return greener > 9.0f || texture.name.contains("forest") ? Cover::Green : Cover::Dry;
        case Surface::Dirt:
            return greener > 17.0f ? Cover::Green : greener > 9.0f ? Cover::Dry : Cover::Earth;
        case Surface::Sand:
            return greener > 11.0f ? Cover::Dry : Cover::Sand;
        case Surface::Rock:
            return redder > 46.0f && greener < 4.0f ? Cover::RedRock : greener > 16.0f ? Cover::Green : Cover::Rock;
        case Surface::Crop:
            return Cover::Field;
        case Surface::Tarmac:
            return Cover::Tarmac;
        case Surface::Rail:
            return Cover::Rail;
        default:
            return Cover::Paved;
        }
    }

    Ground FindGround(const World& world, const files::RoadNetwork& roads, const std::vector<std::vector<Vec3>>& tracks,
                      const WaterMap& water, const Workers& workers)
    {
        return GroundFinder(world, water, workers).Find(roads, tracks);
    }
}
