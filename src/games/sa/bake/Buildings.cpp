#include "games/sa/bake/Buildings.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <map>
#include <string_view>
#include <utility>

#include "core/bake/Pattern.h"
#include "core/bake/Simplify.h"
#include "games/sa/bake/Shading.h"

namespace parallax::sa::baker
{
    namespace
    {
        using bake::ColoredShape;
        using bake::Pattern;

        bool IsStructure(Kind kind)
        {
            return kind == Kind::House || kind == Kind::Concrete || kind == Kind::Steel;
        }

        // The three large towns. Everything else is countryside.
        bool IsInTown(const Vec3& place)
        {
            const float x = place.x;
            const float y = place.y;
            const float northOfLosSantos = x < 680.0f ? -880.0f : x < 1000.0f ? -590.0f : x < 1750.0f ? -560.0f : -900.0f;
            const float eastOfSanFierro = y < -750.0f ? -1750.0f : y < -540.0f ? -1085.0f : -980.0f;
            return (x > 60.0f && y < northOfLosSantos) || (x < eastOfSanFierro && y > -1150.0f && y < 1560.0f) ||
                   (x > 850.0f && y > 560.0f);
        }

        // Machines, tanks and bridges are no houses with a roof.
        bool IsPlant(std::string_view model)
        {
            static const Pattern plant(
                R"(brig|brij|girder|pylon|oil|refin|reftow|reftnk|tank|silo|pipe|cxrf|a51|quarry|crane|derrick|gasbit|)"
                R"(chimney|dam|mast|dish|aero|plane|bonyrd|fuel|gen_|elecstat|substa|transf|^ref|laxrf|hangar|telescope|)"
                R"(teleshed|radar|rocket|missile)");
            return plant.IsIn(model) && !model.contains("tankstop");
        }

        bool IsWood(std::string_view texture)
        {
            static const Pattern wood(R"(gen_log|timber_gz|flatlogs|^planks01$|ghotwood)");
            return wood.IsIn(texture);
        }

        // How much of the area of a box lies within another one, seen from above. In square meters.
        float Overlap(const Part& a, const Part& b, float edge)
        {
            const float x = std::min(a.high.x, b.high.x + edge) - std::max(a.low.x, b.low.x - edge);
            const float y = std::min(a.high.y, b.high.y + edge) - std::max(a.low.y, b.low.y - edge);
            return x > 0.0f && y > 0.0f ? x * y : 0.0f;
        }

        // The parts of the houses that the player can enter, with what stands on their roofs.
        std::vector<std::uint8_t> FindHousesWithDoors(const Parts& parts, const std::vector<files::Entrance>& entrances)
        {
            // Only burglars get into these.
            static const Pattern locked(R"(^sfhs|^lahs|^burhous)");
            std::map<std::pair<long, long>, Vec3> doors;
            for (const files::Entrance& entrance : entrances)
            {
                const Vec3& at = entrance.position;
                constexpr float kSky = 800.0f;
                constexpr float kEdge = 3000.0f;
                if (at.z < kSky && std::fabs(at.x) < kEdge && std::fabs(at.y) < kEdge && !locked.IsIn(entrance.name))
                {
                    doors[{std::lround(at.x), std::lround(at.y)}] = at;
                }
            }

            std::vector<std::uint8_t> result(parts.parts.size());
            for (const auto& [place, door] : doors)
            {
                const Part* house = nullptr;
                float best = 0.0f;
                for (const Part& part : parts.parts)
                {
                    const float x = std::max({part.low.x - door.x, door.x - part.high.x, 0.0f});
                    const float y = std::max({part.low.y - door.y, door.y - part.high.y, 0.0f});
                    const float distance = std::hypot(x, y);
                    if (part.kind != Kind::House || part.high.z - part.low.z <= 2.5f || part.area <= 60.0f || distance >= 4.5f ||
                        part.low.z >= door.z + 3.0f || part.high.z <= door.z + 1.0f)
                    {
                        continue;
                    }
                    // The smallest house is the right one, unless another is clearly closer.
                    const float score = (part.high.x - part.low.x) * (part.high.y - part.low.y) + distance * 60.0f;
                    if (house == nullptr || score < best)
                    {
                        house = &part;
                        best = score;
                    }
                }
                if (house == nullptr)
                {
                    continue;
                }
                for (std::size_t i = 0; i < parts.parts.size(); ++i)
                {
                    const Part& part = parts.parts[i];
                    const float own = std::max(part.high.x - part.low.x, 0.2f) * std::max(part.high.y - part.low.y, 0.2f);
                    const bool isOnIt = part.kind == Kind::House && part.low.z > house->low.z - 2.0f &&
                                        Overlap(part, *house, 0.6f) > 0.8f * own;
                    result[i] |= &part == house || isOnIt;
                }
            }
            return result;
        }

        // How a house looks: a number of a paint. Neighbors differ a little in tone, so a row of houses doesn't melt into
        // one.
        class Paints
        {
        public:
            Paints()
            {
                for (const float light : {0.95f, 0.975f, 1.0f, 1.022f, 1.045f})
                {
                    Add(palette::kHouse, light);
                }
                Add(palette::kHouseWithDoor, 1.0f);
                for (const Paint& paint : palette::kRural)
                {
                    for (const float light : {0.965f, 1.0f, 1.03f})
                    {
                        Add(paint, light);
                    }
                }
                Add(palette::kRuralWithDoor, 1.0f);
                Add(palette::kConcrete, 1.0f);
                Add(palette::kSteel, 1.0f);
                Add(palette::kWood, 1.0f);
            }

            static constexpr std::uint8_t kTownDoor = 5;
            static constexpr std::uint8_t kFirstRural = 6;
            static constexpr std::uint8_t kRuralDoor = 18;
            static constexpr std::uint8_t kConcrete = 19;
            static constexpr std::uint8_t kSteel = 20;
            static constexpr std::uint8_t kWood = 21;

            const Paint& operator[](std::size_t i) const
            {
                return paints_[i];
            }

        private:
            void Add(const Paint& paint, float light)
            {
                paints_.push_back({paint.wall * light, paint.top * light});
            }

            std::vector<Paint> paints_;
        };

        int ChooseRuralColor(const Part& roof, const Color& color, bool isPlant)
        {
            enum
            {
                kRed,
                kOrange,
                kCream,
                kGray,
            };
            const float brightest = std::max({color.red, color.green, color.blue, 1.0f});
            const float warm = (color.red - color.blue) / brightest;
            const float light = (color.red + color.green + color.blue) / 3.0f;
            const Vec3 size = roof.high - roof.low;
            // Always the same number for the same house.
            const Vec3 middle = roof.Middle();
            const auto step = [](float value) { return static_cast<std::int64_t>(std::floor(value / 6.0f)); };
            const std::int64_t mixed = (step(middle.x) * 73856093) ^ (step(middle.y) * 19349663);
            const auto chance = static_cast<int>(((mixed % 100) + 100) % 100);
            if (isPlant)
            {
                return chance < 30 ? kCream : kGray;
            }
            if (size.x * size.y > 1100.0f || size.z > 24.0f)
            {
                return light > 150.0f ? kCream : kGray;
            }
            if (warm > 0.30f)
            {
                return kRed;
            }
            if (warm > 0.17f)
            {
                return chance < 45 ? kRed : kOrange;
            }
            if (light > 165.0f)
            {
                return kCream;
            }
            return chance < 38 ? kRed : chance < 64 ? kOrange : chance < 84 ? kCream : kGray;
        }

        // The color of every house outside the towns, from the picture on its own roof: a number in palette::kRural, or -1.
        std::vector<int> FindRuralColors(const World& world, const Parts& parts)
        {
            struct Roof
            {
                float area = 0.0f;
                Color color; // the sum over its area
            };
            std::vector<Roof> roofs(parts.parts.size());
            for (std::uint32_t face = 0; face < world.faces.size(); ++face)
            {
                if (const std::uint32_t part = parts.partOf[face]; part != Parts::kNone)
                {
                    const Vec3 across = world.At(face).Across();
                    const float area = Length(across) / 2.0f;
                    if (std::fabs(across.z) > 0.35f * 2.0f * area)
                    {
                        const WorldTexture& texture = world.TextureAt(face);
                        roofs[part].area += area;
                        roofs[part].color = roofs[part].color + Color{texture.red, texture.green, texture.blue} * area;
                    }
                }
            }

            const auto isMine = [&](const Part& part) { return part.kind == Kind::House && !IsInTown(part.Middle()); };
            std::vector<int> result(parts.parts.size(), -1);
            // The parts of one object stand together in the list.
            for (std::size_t first = 0; first < parts.parts.size();)
            {
                std::size_t end = first;
                while (end < parts.parts.size() && parts.parts[end].object == parts.parts[first].object)
                {
                    ++end;
                }
                const bool isPlant = IsPlant(world.objects[parts.parts[first].object].name);
                for (std::size_t i = first; i < end; ++i)
                {
                    const Part& part = parts.parts[i];
                    if (!isMine(part))
                    {
                        continue;
                    }
                    // The largest roof over this part speaks for the whole house.
                    std::size_t roof = i;
                    float largest = 0.0f;
                    for (std::size_t j = first; j < end; ++j)
                    {
                        constexpr float kLeast = 6.0f;
                        const Part& other = parts.parts[j];
                        if (roofs[j].area > std::max(kLeast, largest) && isMine(other) && Overlap(part, other, 0.6f) > 0.0f &&
                            other.high.z > part.low.z - 1.0f)
                        {
                            roof = j;
                            largest = roofs[j].area;
                        }
                    }
                    const Color color = roofs[roof].area > 1.0f ? roofs[roof].color * (1.0f / roofs[roof].area)
                                                                : Color{128.0f, 128.0f, 128.0f};
                    result[i] = ChooseRuralColor(parts.parts[roof], color, isPlant);
                }
                first = end;
            }
            return result;
        }

        // Faces that are simplified together: they lie in one square of the map and have the same paint.
        struct Group
        {
            std::uint64_t key;
            std::uint32_t face;
        };
    }

    std::vector<std::uint8_t> FindPlates(const World& world, const Ground& ground, const Parts& parts)
    {
        constexpr float kLargePlate = 150.0f; // square meters
        std::vector<std::uint8_t> isLevel(world.faces.size());
        std::vector<float> areas(parts.parts.size());
        std::vector<float> heights(world.faces.size());
        for (std::uint32_t face = 0; face < world.faces.size(); ++face)
        {
            if (!IsStructure(parts.kinds[face]))
            {
                continue;
            }
            const Triangle triangle = world.At(face);
            const Vec3 across = triangle.Across();
            const float length = Length(across);
            const Vec3 middle = triangle.Middle();
            heights[face] = middle.z - ground.HeightAt(middle);
            if (across.z > 0.7f * length && heights[face] < 2.3f && heights[face] > -1.5f)
            {
                isLevel[face] = 1;
                areas[parts.partOf[face]] += length / 2.0f;
            }
        }
        for (std::uint32_t face = 0; face < world.faces.size(); ++face)
        {
            isLevel[face] = isLevel[face] && (heights[face] < 0.6f || areas[parts.partOf[face]] > kLargePlate);
        }
        return isLevel;
    }

    void AddBuildings(const World& world, const Ground& ground, const Parts& parts, const std::vector<std::uint8_t>& plates,
                      const std::vector<files::Entrance>& entrances, const Workers& workers, bake::SceneBuilder& scene)
    {
        const Paints paints;
        const std::vector<std::uint8_t> hasDoor = FindHousesWithDoors(parts, entrances);
        const std::vector<int> rural = FindRuralColors(world, parts);
        std::vector<std::uint8_t> houseOf(parts.parts.size());
        for (std::size_t i = 0; i < houseOf.size(); ++i)
        {
            const auto tone = static_cast<std::uint8_t>(((parts.parts[i].object * 2654435761ull) >> 7) % 5);
            houseOf[i] = rural[i] < 0 ? (hasDoor[i] ? Paints::kTownDoor : tone)
                         : hasDoor[i] ? Paints::kRuralDoor
                                      : static_cast<std::uint8_t>(Paints::kFirstRural + 3 * rural[i] + tone % 3);
        }
        std::vector<std::uint8_t> isWood(world.textures.size());
        std::ranges::transform(world.textures, isWood.begin(), [](const WorldTexture& texture) { return IsWood(texture.name); });

        struct Level
        {
            map::Detail detail;
            float error;        // how far shapes may move, in meters
            float smallestPart; // meters
            float smallestFace; // square meters
            float cell;         // the side of the squares that are simplified at once
        };
        constexpr Level kLevels[] = {{map::Detail::Full, 0.3f, 2.2f, 0.02f, 128.0f},
                                     {map::Detail::Simple, 1.1f, 8.0f, 0.3f, 128.0f},
                                     {map::Detail::Far, 3.0f, 18.0f, 2.0f, 400.0f}};
        for (const Level& level : kLevels)
        {
            std::vector<Group> sorted;
            for (std::uint32_t face = 0; face < world.faces.size(); ++face)
            {
                const Kind kind = parts.kinds[face];
                if (plates[face] || !IsStructure(kind))
                {
                    continue;
                }
                const Part& part = parts.parts[parts.partOf[face]];
                const float size = part.Size();
                if (size < level.smallestPart)
                {
                    continue;
                }
                const std::uint64_t paint = kind == Kind::Concrete ? Paints::kConcrete
                                            : kind == Kind::Steel  ? Paints::kSteel
                                            : isWood[world.textureOf[face]] ? Paints::kWood
                                                                            : houseOf[parts.partOf[face]];
                // Parts stay whole, except for the few that are longer than several squares.
                constexpr float kLong = 420.0f;
                const Vec3 middle = size > kLong ? world.At(face).Middle() : part.Middle();
                const auto cell = [&](float value) { return static_cast<std::uint64_t>((value + 4096.0f) / level.cell); };
                sorted.push_back({cell(middle.y) << 40 | cell(middle.x) << 16 | paint, face});
            }
            std::ranges::stable_sort(sorted, {}, &Group::key);
            std::vector<std::size_t> starts;
            for (std::size_t i = 0; i < sorted.size(); ++i)
            {
                if (i == 0 || sorted[i].key != sorted[i - 1].key)
                {
                    starts.push_back(i);
                }
            }
            starts.push_back(sorted.size());

            std::vector<std::vector<ColoredShape>> results(starts.size() - 1);
            workers.ForEach(results.size(), [&](std::size_t i)
            {
                std::vector<Shape> triangles;
                for (std::size_t j = starts[i]; j < starts[i + 1]; ++j)
                {
                    const auto [a, b, c] = world.At(sorted[j].face);
                    triangles.push_back({a, b, c});
                }
                const auto paint = static_cast<std::size_t>(sorted[starts[i]].key & 0xFFFF);
                const bool isHouse = paint < Paints::kConcrete;
                bake::Mesh mesh = bake::Weld(triangles);
                bake::Simplify(mesh, isHouse ? level.error : 0.8f * level.error);
                for (std::size_t t = 0; t < mesh.TriangleCount(); ++t)
                {
                    const Shape shape = mesh.At(t);
                    if (Length(Cross(shape[1] - shape[0], shape[2] - shape[0])) > 2.0f * level.smallestFace)
                    {
                        results[i].push_back({shape, ShadeStructure(shape, paints[paint], ground, true)});
                    }
                }
            });
            for (std::vector<ColoredShape>& result : results)
            {
                scene.Add(level.detail, map::Layer::Buildings, result);
                result = std::vector<ColoredShape>(); // {} would keep the memory
            }
            scene.Pack(workers);
        }
    }
}
