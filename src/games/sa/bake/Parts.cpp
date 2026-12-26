#include "games/sa/bake/Parts.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <string_view>
#include <utility>

#include "core/bake/Pattern.h"
#include "core/bake/Sets.h"

namespace parallax::sa::baker
{
    namespace
    {
        using bake::Pattern;

        // What the name of a texture says besides its surface.
        enum TextureTrait : std::uint16_t
        {
            kSeeThrough = 1,
            kBars = 2,
            kFence = 4,
            kWindow = 8,
            kSteel = 16,
            kGlass = 32,  // glass, lights and signs, on walls that are no house
            kStrong = 64, // concrete, brick and steel, on walls that are no house either
            kAdvertisement = 128,
        };

        std::uint16_t TraitsOf(const WorldTexture& texture)
        {
            static const Pattern fence(
                R"(fence|fenc|railing|mesh|wire|handrail|barrier|hedge|bush|plant|flower|tree|palm|ivy|fire_?esc)");
            static const Pattern window(R"(win|glass|bonav|gls|door|shutter|hoophouse|scaffoldscreen)");
            static const Pattern steel(R"(goldengate|girder|rustc|steel|metal|shipmet)");
            static const Pattern glass(
                R"(bonav|light|glass|neon|refl|_gls|window|scaffold|shutter|billb|sign|banner)");
            static const Pattern strong(
                R"(tunnel|tunwil|concr|dock|retain|storm|block|pier|dam_|bridge|rail|brick|stone|pave|algae|wharf|)"
                R"(sub_pen|oldpaint|freeway|sea_?wall|steel|metal|rust|girder|crane)");
            static const Pattern advertisement(
                R"(^eris_|^semi\d?dirty|^base5_|prolaps|victim_bboard|^heat_0|^homies_|^bobo|didersachs|cokopops|^ads0|)"
                R"(hardon_1|gaulle_|suburbansign|wellstacked|sprunk|fossiloil|sodom_law|dogbill|streak_billbd|starballs|)"
                R"(michelle_car|sunbillb|bboard|boardgate|roadsback|hiwayout|burgershotsign|pizzasign|247sign|24hoursign|)"
                R"(sexsign|gassign|motelsign|laconca01|carparksign|cluckbell01_law|gangsign|dirtringtex1|planks01$)");
            const std::string_view name = texture.name;
            return static_cast<std::uint16_t>(
                (texture.hasHoles && texture.opacity < 0.9f ? kSeeThrough : 0) | (IsPatternOfBars(name) ? kBars : 0) |
                (fence.IsIn(name) ? kFence : 0) | (window.IsIn(name) ? kWindow : 0) | (steel.IsIn(name) ? kSteel : 0) |
                (glass.IsIn(name) ? kGlass : 0) | (strong.IsIn(name) ? kStrong : 0) |
                (advertisement.IsIn(name) ? kAdvertisement : 0));
        }

        // What the name of a model says.
        struct ObjectTraits
        {
            bool isStructure; // a bridge, a road, a dam
            bool isTree;
            bool isBoard; // for advertisements
            bool isTall;  // things that stay although they are thin
            bool isFence;
            bool isRoadSign;
            bool isPath; // the wooden ways on Mount Chiliad

            explicit ObjectTraits(std::string_view name)
            {
                static const Pattern structure(
                    R"(bridg|brig_|brig\d|_brig|brij|railbri|ggbr|flyover|viaduct|freeway|hiway|hway|junction|bigjunct|)"
                    R"(road|_rd|tunnel|trainline|railway|pylon|support|river|stormd|dam|grnd|ground|landbit|land_|_land)");
                static const Pattern tree(R"((?<!s)tree|palm(?!os|cst)|bush|_fern|hedge)");
                static const Pattern board(R"(billbrd|billboard|bboardsign|addboard|mallsigns|gassign|gassgn)");
                static const Pattern tall(R"(brig|brij|support|arch|tower|tun|jetty|pier)");
                static const Pattern fence(R"(fence|fnce|fenc\d|_fnc)");
                static const Pattern roadSign(R"(roadsign|rdsign|runsign)");
                isStructure = structure.IsIn(name);
                isTree = tree.IsIn(name);
                isBoard = board.IsIn(name);
                isTall = tall.IsIn(name);
                isFence = fence.IsIn(name);
                isRoadSign = roadSign.IsIn(name);
                isPath = name.contains("mountwalk");
            }
        };

        // All that the rules want to know about a part. Areas are in square meters, heights in meters over the ground.
        struct Facts
        {
            float level = 0.0f; // the area of its level faces
            float wall = 0.0f;  // and of its upright ones
            float roof = 0.0f;  // level faces high above the ground
            float natural = 0.0f; // these are shares of the whole area, 0 to 1
            float water = 0.0f;
            float building = 0.0f;
            float seeThrough = 0.0f;
            float bars = 0.0f;
            float fence = 0.0f;
            float awayFromGround = 0.0f; // the share of its corners that are not close to the ground
            float top = 0.0f;
            float bottom = 0.0f;
            float height = 0.0f; // from its bottom to its top
            float mostArea = 0.0f;
        };

        class ObjectSorter
        {
        public:
            ObjectSorter(const World& world, const Ground& ground, const std::vector<std::uint16_t>& textures)
                : world_(world), ground_(ground), textures_(textures)
            {
            }

            // Finds the parts of an object. `partOf` gets the number of the part for each face of the object.
            std::vector<Part> Sort(std::uint32_t object, std::vector<std::uint32_t>& partOf)
            {
                object_ = object;
                faces_.clear();
                const WorldObject& info = world_.objects[object];
                float groundArea = 0.0f;
                float area = 0.0f;
                partOf.assign(info.faceCount, Parts::kNone);
                for (std::uint32_t face = info.firstFace; face < info.firstFace + info.faceCount; ++face)
                {
                    const float own = Length(world_.At(face).Across()) / 2.0f;
                    area += own;
                    if (ground_.faces[face] != 0)
                    {
                        groundArea += own;
                    }
                    else if (world_.TextureAt(face).surface != Surface::Nothing && own > 1e-4f)
                    {
                        faces_.push_back(face);
                    }
                }
                if (faces_.empty())
                {
                    return {};
                }
                isMostlyGround_ = groundArea > 0.35f * area;
                Connect();
                Measure();
                Decide(ObjectTraits(info.name));
                for (std::size_t i = 0; i < faces_.size(); ++i)
                {
                    partOf[faces_[i] - info.firstFace] = numbers_[i];
                }
                return std::move(parts_);
            }

        private:
            // Faces that share a corner belong together.
            void Connect()
            {
                struct Corner
                {
                    std::array<int, 3> place;
                    std::uint32_t number;
                };
                std::vector<Corner> corners;
                corners.reserve(faces_.size() * 3);
                for (const std::uint32_t face : faces_)
                {
                    for (const std::uint32_t corner : world_.faces[face])
                    {
                        const Vec3& at = world_.corners[corner];
                        const auto round = [](float value) { return static_cast<int>(std::lround(value * 16.0f)); };
                        const auto number = static_cast<std::uint32_t>(corners.size() / 3);
                        corners.push_back({{round(at.x), round(at.y), round(at.z)}, number});
                    }
                }
                std::ranges::sort(corners, {}, &Corner::place);
                bake::Sets sets(faces_.size());
                for (std::size_t i = 1; i < corners.size(); ++i)
                {
                    if (corners[i].place == corners[i - 1].place)
                    {
                        sets.Join(corners[i].number, corners[i - 1].number);
                    }
                }
                parts_.assign(sets.Number(), Part{});
                facts_.assign(parts_.size(), Facts{});
                numbers_.resize(faces_.size());
                for (std::uint32_t i = 0; i < faces_.size(); ++i)
                {
                    numbers_[i] = sets.Group(i);
                }
            }

            void Measure()
            {
                constexpr float kFar = 1e9f;
                for (Part& part : parts_)
                {
                    part.object = static_cast<std::uint16_t>(object_);
                    part.low = {kFar, kFar, kFar};
                    part.high = {-kFar, -kFar, -kFar};
                }
                std::vector<std::vector<float>> groundHeights(parts_.size());
                for (std::size_t i = 0; i < faces_.size(); ++i)
                {
                    const std::uint32_t face = faces_[i];
                    const Triangle triangle = world_.At(face);
                    const Vec3 across = triangle.Across();
                    const float area = Length(across) / 2.0f;
                    const float up = across.z / (2.0f * area);
                    const WorldTexture& texture = world_.TextureAt(face);
                    const std::uint16_t traits = textures_[world_.textureOf[face]];
                    Part& part = parts_[numbers_[i]];
                    Facts& facts = facts_[numbers_[i]];
                    part.area += area;
                    float over = 0.0f;
                    for (const Vec3& corner : {triangle.a, triangle.b, triangle.c})
                    {
                        part.low = {std::min(part.low.x, corner.x), std::min(part.low.y, corner.y),
                                    std::min(part.low.z, corner.z)};
                        part.high = {std::max(part.high.x, corner.x), std::max(part.high.y, corner.y),
                                     std::max(part.high.z, corner.z)};
                        const float height = ground_.HeightAt(corner);
                        groundHeights[numbers_[i]].push_back(height);
                        over += (corner.z - height) / 3.0f;
                        facts.awayFromGround += corner.z - height < -1.3f || corner.z - height > 2.6f ? 1.0f : 0.0f;
                    }
                    facts.level += up > 0.55f ? area : 0.0f;
                    facts.wall += std::fabs(up) < 0.4f ? area : 0.0f;
                    facts.roof += up > 0.35f && over > 2.4f ? area : 0.0f;
                    facts.natural += IsNatural(texture.surface) ? area : 0.0f;
                    facts.water += texture.surface == Surface::Water ? area : 0.0f;
                    facts.building += texture.surface == Surface::Roof || texture.surface == Surface::Wall ? area : 0.0f;
                    facts.seeThrough += (traits & kSeeThrough) != 0 && (traits & kWindow) == 0 ? area : 0.0f;
                    facts.bars += (traits & kSeeThrough) != 0 && (traits & kBars) != 0 ? area : 0.0f;
                    facts.fence += (traits & kFence) != 0 ? area : 0.0f;
                    if (area >= facts.mostArea)
                    {
                        facts.mostArea = area;
                        part.texture = world_.textureOf[face];
                    }
                }
                for (std::size_t i = 0; i < parts_.size(); ++i)
                {
                    Part& part = parts_[i];
                    Facts& facts = facts_[i];
                    for (float* share :
                         {&facts.natural, &facts.water, &facts.building, &facts.seeThrough, &facts.bars, &facts.fence})
                    {
                        *share /= std::max(part.area, 1e-6f);
                    }
                    std::vector<float>& heights = groundHeights[i];
                    facts.awayFromGround /= static_cast<float>(heights.size());
                    const auto middle = heights.begin() + static_cast<std::ptrdiff_t>(heights.size() / 2);
                    std::ranges::nth_element(heights, middle);
                    facts.top = part.high.z - *middle;
                    facts.bottom = part.low.z - *middle;
                    facts.height = part.high.z - part.low.z;
                }
                MeasureFootprints();
            }

            // The smallest rectangle around each part, seen from above.
            void MeasureFootprints()
            {
                struct Range
                {
                    float low = 1e9f;
                    float high = -1e9f;

                    void Add(float value)
                    {
                        low = std::min(low, value);
                        high = std::max(high, value);
                    }
                };
                std::vector<float> smallest(parts_.size(), std::numeric_limits<float>::max());
                std::vector<std::array<Range, 2>> ranges(parts_.size());
                for (int degrees = 0; degrees < 90; degrees += 10)
                {
                    const float angle = static_cast<float>(degrees) * std::numbers::pi_v<float> / 180.0f;
                    const float cos = std::cos(angle);
                    const float sin = std::sin(angle);
                    std::ranges::fill(ranges, std::array<Range, 2>{});
                    for (std::size_t i = 0; i < faces_.size(); ++i)
                    {
                        auto& [across, along] = ranges[numbers_[i]];
                        for (const std::uint32_t corner : world_.faces[faces_[i]])
                        {
                            const Vec3& at = world_.corners[corner];
                            across.Add(at.x * cos + at.y * sin);
                            along.Add(at.y * cos - at.x * sin);
                        }
                    }
                    for (std::size_t i = 0; i < parts_.size(); ++i)
                    {
                        const float a = ranges[i][0].high - ranges[i][0].low;
                        const float b = ranges[i][1].high - ranges[i][1].low;
                        if (a * b < smallest[i])
                        {
                            smallest[i] = a * b;
                            parts_[i].width = std::min(a, b);
                            parts_[i].length = std::max(a, b);
                        }
                    }
                }
            }

            bool HasTrait(const Part& part, TextureTrait trait) const
            {
                return (textures_[part.texture] & trait) != 0;
            }

            // The rules, from the general to the special. The later ones correct the earlier.
            void Decide(const ObjectTraits& object)
            {
                const std::size_t count = parts_.size();
                std::vector<bool> isBare(count); // walls without a roof
                std::vector<std::size_t> roofs;
                for (std::size_t i = 0; i < count; ++i)
                {
                    parts_[i].kind = FirstGuess(parts_[i], facts_[i], object);
                    const Facts& facts = facts_[i];
                    if (parts_[i].kind == Kind::House)
                    {
                        isBare[i] = facts.roof < 4.0f || (Thickness(facts) < 0.8f && facts.height < 6.0f &&
                                                          facts.level < 0.3f * facts.wall);
                        if (facts.roof >= 8.0f && !isBare[i])
                        {
                            roofs.push_back(i);
                        }
                    }
                }

                for (std::size_t i = 0; i < count; ++i)
                {
                    Part& part = parts_[i];
                    const Facts& facts = facts_[i];
                    Kind& kind = part.kind;
                    const auto isBuilt = [&kind] { return kind == Kind::House || kind == Kind::Concrete || kind == Kind::Steel; };

                    // Walls that stand alone are a fence when they are low and concrete when they are high.
                    const bool isCovered = isBare[i] && IsUnder(part, roofs);
                    if (isBare[i] && !isCovered)
                    {
                        if (facts.height < 6.0f && Thickness(facts) < 0.8f)
                        {
                            kind = Kind::Nothing;
                        }
                        if (facts.height >= 6.0f && HasTrait(part, kStrong))
                        {
                            kind = Kind::Concrete;
                        }
                        if (HasTrait(part, kGlass))
                        {
                            kind = Kind::Nothing;
                        }
                    }
                    if (kind == Kind::House && part.area < 2.0f * part.length && part.length > 22.0f && facts.height < 9.0f)
                    {
                        kind = Kind::Nothing; // cables and gutters
                    }

                    // Walls with holes for windows go all around a house; other things with holes are bars or fences.
                    const bool goesAround = isCovered && facts.wall > 0.62f * 2.0f * (part.width + part.length) * facts.height &&
                                            facts.height > 2.2f && part.width > 2.5f && facts.bars < 0.4f;
                    if (facts.seeThrough > 0.5f && kind != Kind::Water && !(goesAround && kind == Kind::House))
                    {
                        kind = facts.bars > 0.4f ? Kind::Bars : Kind::Nothing;
                    }
                    if (facts.fence > 0.6f && facts.height < 8.0f && facts.bars < 0.4f && !goesAround)
                    {
                        kind = Kind::Nothing;
                    }

                    // A thin wall is no house either, unless a roof rests on it.
                    bool isHeld = false;
                    if (kind == Kind::House && part.width < 0.8f && facts.height < 14.0f)
                    {
                        isHeld = facts.height > 1.8f && HoldsRoof(i, roofs);
                        kind = isHeld ? kind : Kind::Nothing;
                    }
                    if (object.isTree && kind == Kind::House)
                    {
                        kind = Kind::Nothing;
                    }

                    // Advertisements would hang in the air without their posts, which are too thin for the map.
                    if (isBuilt() && part.width < 3.0f && (HasTrait(part, kAdvertisement) || object.isBoard) &&
                        facts.bottom > 1.5f)
                    {
                        kind = Kind::Nothing;
                    }
                    // Garden walls and dividers of roads are thinner than a line of the map.
                    const bool isLowWall = facts.awayFromGround < 0.2f && facts.level < 0.3f * facts.wall && part.length > 5.0f &&
                                           facts.roof < std::max(4.0f, 0.06f * facts.wall) && !object.isTall;
                    if ((kind == Kind::House || kind == Kind::Concrete) && isLowWall && !isHeld &&
                        !(isCovered && facts.height > 2.2f && part.width > 2.5f))
                    {
                        kind = Kind::Nothing;
                    }
                    if ((isBuilt() || kind == Kind::Bars) && object.isFence && facts.height < 9.0f &&
                        facts.level < 0.5f * facts.wall + 5.0f)
                    {
                        kind = Kind::Nothing;
                    }
                    // Boards over the roads, and thin sheets that only borrow the texture of the ground.
                    if (object.isRoadSign || (kind == Kind::Rock && part.width < 1.2f && facts.bottom > 0.8f))
                    {
                        kind = Kind::Nothing;
                    }
                    if (object.isPath && kind == Kind::House)
                    {
                        kind = Kind::Concrete;
                    }
                }
            }

            // How thick a wall is, from the area of its top.
            static float Thickness(const Facts& facts)
            {
                return 2.0f * facts.height * facts.level / std::max(facts.wall, 0.1f);
            }

            Kind FirstGuess(const Part& part, const Facts& facts, const ObjectTraits& object) const
            {
                Kind kind = Kind::House;
                const bool hasRoof = facts.roof > 25.0f && facts.wall > 0.35f * facts.roof && facts.building > 0.45f;
                if ((isMostlyGround_ || object.isStructure) && !hasRoof)
                {
                    kind = object.isStructure && HasTrait(part, kSteel) ? Kind::Steel : Kind::Concrete;
                }
                if (facts.natural > 0.55f || (facts.natural > 0.3f && isMostlyGround_))
                {
                    kind = Kind::Rock;
                }
                if (facts.water > 0.5f)
                {
                    kind = Kind::Water;
                }
                const bool isLow = facts.top < 0.82f && facts.bottom > -4.0f && facts.roof < 4.0f;
                if (isLow && kind != Kind::Rock && kind != Kind::Water)
                {
                    kind = facts.level > 25.0f ? Kind::Ground : Kind::Nothing;
                }
                const bool isSmall = part.area < 1.5f || (part.length < 2.4f && facts.height < 2.4f);
                const bool isPole = part.width < 1.3f && part.length < 2.6f && facts.height > 1.5f && facts.height < 24.0f;
                const bool isThin = part.width < 0.6f && facts.height < 4.2f;
                const bool isKerb = facts.height < 1.0f && part.width < 1.6f;
                const bool isSmallRock = part.length < 3.0f || part.area < 6.0f;
                if (kind == Kind::Rock ? isSmallRock : isSmall || isPole || isThin || isKerb)
                {
                    kind = Kind::Nothing;
                }
                return kind;
            }

            // Whether roofs of the same object cover a good part of a wall.
            bool IsUnder(const Part& wall, const std::vector<std::size_t>& roofs) const
            {
                constexpr float kEdge = 0.6f;
                float covered = 0.0f;
                for (const std::size_t i : roofs)
                {
                    const Part& roof = parts_[i];
                    const float x = std::min(wall.high.x, roof.high.x + kEdge) - std::max(wall.low.x, roof.low.x - kEdge);
                    const float y = std::min(wall.high.y, roof.high.y + kEdge) - std::max(wall.low.y, roof.low.y - kEdge);
                    covered += std::max(x, 0.0f) * std::max(y, 0.0f);
                }
                const float own = std::max(wall.high.x - wall.low.x, 0.3f) * std::max(wall.high.y - wall.low.y, 0.3f);
                return covered > 0.4f * std::max(own, 0.1f);
            }

            bool HoldsRoof(std::size_t wall, const std::vector<std::size_t>& roofs) const
            {
                const Vec3& low = parts_[wall].low;
                const Vec3& high = parts_[wall].high;
                return std::ranges::any_of(roofs, [&](std::size_t i)
                {
                    const Part& roof = parts_[i];
                    return i != wall && low.x >= roof.low.x - 1.0f && low.y >= roof.low.y - 1.0f &&
                           high.x <= roof.high.x + 1.0f && high.y <= roof.high.y + 1.0f && high.z > roof.low.z - 1.2f &&
                           high.z < roof.high.z + 1.5f;
                });
            }

            const World& world_;
            const Ground& ground_;
            const std::vector<std::uint16_t>& textures_;
            std::uint32_t object_ = 0;
            bool isMostlyGround_ = false;
            std::vector<std::uint32_t> faces_;
            std::vector<std::uint32_t> numbers_; // of the part of each of these faces
            std::vector<Part> parts_;
            std::vector<Facts> facts_;
        };
    }

    Parts FindParts(const World& world, const Ground& ground, const Workers& workers)
    {
        std::vector<std::uint16_t> traits(world.textures.size());
        workers.ForEach(world.textures.size(), [&](std::size_t i) { traits[i] = TraitsOf(world.textures[i]); });

        Parts result;
        result.kinds.assign(world.faces.size(), Kind::Nothing);
        result.partOf.assign(world.faces.size(), Parts::kNone);
        std::vector<std::vector<Part>> parts(world.objects.size());
        std::vector<std::vector<std::uint32_t>> partOf(world.objects.size());
        workers.ForEach(world.objects.size(), [&](std::size_t i)
        { parts[i] = ObjectSorter(world, ground, traits).Sort(static_cast<std::uint32_t>(i), partOf[i]); });

        for (std::size_t i = 0; i < world.objects.size(); ++i)
        {
            const auto first = static_cast<std::uint32_t>(result.parts.size());
            for (std::uint32_t j = 0; j < world.objects[i].faceCount; ++j)
            {
                const std::uint32_t face = world.objects[i].firstFace + j;
                if (ground.faces[face] != 0)
                {
                    result.kinds[face] = Kind::Ground;
                }
                else if (partOf[i][j] != Parts::kNone)
                {
                    result.kinds[face] = parts[i][partOf[i][j]].kind;
                    result.partOf[face] = first + partOf[i][j];
                }
            }
            result.parts.insert(result.parts.end(), parts[i].begin(), parts[i].end());
        }
        return result;
    }
}
