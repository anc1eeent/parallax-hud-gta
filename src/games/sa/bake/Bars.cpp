#include "games/sa/bake/Bars.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "core/Log.h"
#include "core/bake/Filters.h"
#include "core/files/Textures.h"
#include "games/sa/bake/Shading.h"

namespace parallax::sa::baker
{
    namespace
    {
        // The dictionaries with the textures of some models, and the ones that these borrow from.
        std::set<std::string> DictionariesOf(const std::set<std::string>& models, const files::Level& level)
        {
            std::set<std::string> result;
            for (const auto& [number, object] : level.objects)
            {
                if (!models.contains(object.model))
                {
                    continue;
                }
                std::string name = object.textures;
                while (result.insert(name).second)
                {
                    const auto parent = level.textureParents.find(name);
                    if (parent == level.textureParents.end())
                    {
                        break;
                    }
                    name = parent->second;
                }
            }
            return result;
        }

        // The pictures of the holes, by the names of their textures. If several textures have the same name, the largest
        // one is the best.
        std::map<std::string, files::OpacityPicture> ReadPatterns(const std::set<std::string>& dictionaries,
                                                                  const std::set<std::string>& names,
                                                                  const files::Archives& archives)
        {
            std::map<std::string, files::OpacityPicture> result;
            for (const std::string& dictionary : dictionaries)
            {
                if (!archives.Has(dictionary + ".txd"))
                {
                    continue;
                }
                try
                {
                    for (files::OpacityPicture& picture : files::ReadOpacity(archives.Read(dictionary + ".txd")))
                    {
                        if (picture.values.empty() || !names.contains(picture.name))
                        {
                            continue;
                        }
                        files::OpacityPicture& best = result[picture.name];
                        if (picture.values.size() > best.values.size())
                        {
                            best = std::move(picture);
                        }
                    }
                }
                catch (const files::FileError& error)
                {
                    log::Warning("Map: the patterns of {}.txd are left out: {}", dictionary, error.what());
                }
            }
            return result;
        }

        // A square picture whose side is a power of two.
        Grid<std::uint8_t> MakeSquare(const files::OpacityPicture& picture)
        {
            constexpr std::uint32_t kLargest = 256;
            const auto side = static_cast<int>(std::min(kLargest, std::max(picture.width, picture.height)));
            Grid<std::uint8_t> source(static_cast<int>(picture.width), static_cast<int>(picture.height));
            std::ranges::copy(picture.values, source.Data());
            if (source.Width() == side && source.Height() == side)
            {
                return source;
            }
            Grid<std::uint8_t> result(side, side);
            const float stepX = static_cast<float>(source.Width()) / static_cast<float>(side);
            const float stepY = static_cast<float>(source.Height()) / static_cast<float>(side);
            for (int y = 0; y < side; ++y)
            {
                for (int x = 0; x < side; ++x)
                {
                    const float value =
                        bake::Between(source, (static_cast<float>(x) + 0.5f) * stepX, (static_cast<float>(y) + 0.5f) * stepY);
                    result.At(x, y) = static_cast<std::uint8_t>(value + 0.5f);
                }
            }
            return result;
        }

        // The game often has the same sheet twice, for its two sides. This number is the same for both.
        std::array<int, 9> KeyOf(const Shape& shape)
        {
            std::array<std::array<int, 3>, 3> corners{};
            for (std::size_t i = 0; i < 3; ++i)
            {
                const auto round = [](float value) { return static_cast<int>(std::lround(value * 8.0f)); };
                corners[i] = {round(shape[i].x), round(shape[i].y), round(shape[i].z)};
            }
            std::ranges::sort(corners);
            std::array<int, 9> key{};
            for (std::size_t i = 0; i < 9; ++i)
            {
                key[i] = corners[i / 3][i % 3];
            }
            return key;
        }
    }

    bake::Bars MakeBars(const World& world, const Ground& ground, const Parts& parts, const files::Level& level,
                        const files::Archives& archives, const Workers& workers, bake::SceneBuilder& scene)
    {
        std::vector<std::uint32_t> faces;
        std::set<std::string> names;
        std::set<std::string> models;
        for (std::uint32_t face = 0; face < world.faces.size(); ++face)
        {
            if (parts.kinds[face] == Kind::Bars)
            {
                faces.push_back(face);
                names.insert(world.TextureAt(face).name);
                models.insert(world.objects[world.objectOf[face]].name);
            }
        }
        const std::map<std::string, files::OpacityPicture> patterns =
            ReadPatterns(DictionariesOf(models, level), names, archives);

        bake::Bars result;
        std::map<std::string, std::uint32_t> numbers;
        std::set<std::array<int, 9>> known;
        std::vector<bake::ColoredShape> solid;
        for (const std::uint32_t face : faces)
        {
            const auto [a, b, c] = world.At(face);
            const Shape shape{a, b, c};
            const std::string& name = world.TextureAt(face).name;
            const WorldObject& object = world.objects[world.objectOf[face]];
            const std::vector<files::TextureCoordinate>& coordinates = world.coordinates[object.model];
            const auto pattern = patterns.find(name);
            if (pattern == patterns.end() || coordinates.empty())
            {
                solid.push_back({shape, ShadeStructure(shape, palette::kSteel, ground, true)});
                continue;
            }
            constexpr float kSmallest = 0.05f; // square meters
            if (Length(Cross(b - a, c - a)) / 2.0f <= kSmallest || !known.insert(KeyOf(shape)).second)
            {
                continue;
            }
            const auto [number, isNew] = numbers.emplace(name, static_cast<std::uint32_t>(numbers.size()));
            if (isNew)
            {
                result.patterns.push_back(MakeSquare(pattern->second));
            }
            bake::BarSheet sheet{shape, ShadeStructure(shape, palette::kBars, ground, false), {}, number->second};
            // The pattern repeats, so small numbers do as well as large ones, and they are more precise.
            const files::TextureCoordinate* places = &coordinates[3 * (face - object.firstFace)];
            const float left = std::floor(std::min({places[0].u, places[1].u, places[2].u}));
            const float bottom = std::floor(std::min({places[0].v, places[1].v, places[2].v}));
            for (std::size_t i = 0; i < 3; ++i)
            {
                sheet.places[i] = {places[i].u - left, places[i].v - bottom};
            }
            result.sheets.push_back(sheet);
        }
        scene.Add(map::Detail::Full, map::Layer::Buildings, solid);
        scene.Add(map::Detail::Simple, map::Layer::Buildings, solid);
        scene.Pack(workers);
        return result;
    }
}
