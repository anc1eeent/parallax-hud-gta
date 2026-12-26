#include "games/sa/bake/World.h"

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <limits>
#include <map>
#include <set>
#include <string_view>
#include <tuple>
#include <unordered_map>
#include <utility>

#include "core/Log.h"
#include "core/files/Textures.h"

namespace parallax::sa::baker
{
    namespace
    {
        // Definition files with things that the map leaves out: plants, lamps, crates, the bed of the sea.
        constexpr std::string_view kLeftOut[] = {"vegepart",  "procobj", "dynamic",  "dynamic2", "barriers",
                                                 "multiobj",  "seabed",  "levelxre", "veh_mods"};
        constexpr int kHour = 12;

        // Simple models that the game shows far away, in place of the real ones.
        bool IsSimpleModel(std::string_view model)
        {
            return model.contains("lod");
        }

        // The numbers of things in the order in which a disk reads them the fastest.
        template <typename T, typename Name>
        std::vector<std::size_t> InDiskOrder(const std::vector<T>& things, const files::Archives& archives, Name&& name)
        {
            std::vector<std::pair<std::uint64_t, std::size_t>> places;
            for (std::size_t i = 0; i < things.size(); ++i)
            {
                places.emplace_back(archives.Place(name(things[i])), i);
            }
            std::ranges::sort(places);
            std::vector<std::size_t> order;
            for (const auto& [place, i] : places)
            {
                order.push_back(i);
            }
            return order;
        }

        // Reads files in parallel and leaves out the damaged ones. Calls read(i) for every thing.
        template <typename T, typename Name, typename Read>
        void ReadAll(const std::vector<T>& things, const files::Archives& archives, const Workers& workers,
                     std::string_view what, Name&& name, Read&& read)
        {
            const std::vector<std::size_t> order = InDiskOrder(things, archives, name);
            std::atomic<int> missing = 0;
            workers.ForEach(order.size(), [&](std::size_t i)
            {
                const std::string file = name(things[order[i]]);
                try
                {
                    read(order[i], archives.Read(file));
                }
                catch (const files::FileError& error)
                {
                    constexpr int kMostWarnings = 10;
                    if (++missing <= kMostWarnings)
                    {
                        log::Warning("Map: {} is left out: {}", file, error.what());
                    }
                }
            });
            log::Info("Map: read {} {}, {} missing", things.size(), what, missing.load());
        }

        using Summaries = std::unordered_map<std::string, files::TextureSummary>; // by the name of the texture

        // The colors of a texture, from the dictionary of the model or from the ones that it borrows from.
        const files::TextureSummary* FindTexture(const std::unordered_map<std::string, Summaries>& dictionaries,
                                                 const files::Level& level, std::string dictionary, const std::string& name)
        {
            constexpr int kMostParents = 8;
            for (int i = 0; i < kMostParents; ++i)
            {
                if (const auto found = dictionaries.find(dictionary); found != dictionaries.end())
                {
                    if (const auto texture = found->second.find(name); texture != found->second.end())
                    {
                        return &texture->second;
                    }
                }
                const auto parent = level.textureParents.find(dictionary);
                if (parent == level.textureParents.end())
                {
                    break;
                }
                dictionary = parent->second;
            }
            return nullptr;
        }
    }

    Place::Place(const files::Placement& placement) : offset_(placement.position)
    {
        const float x = -placement.rotation.x;
        const float y = -placement.rotation.y;
        const float z = -placement.rotation.z;
        const float w = placement.rotation.w;
        rows_[0] = {1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)};
        rows_[1] = {2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)};
        rows_[2] = {2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)};
    }

    World LoadWorld(const files::Level& level, const files::Archives& archives, const Workers& workers)
    {
        std::vector<files::Placement> placements = files::OutdoorPlacements(level, kHour, kLeftOut);
        std::erase_if(placements,
                      [&](const files::Placement& placement) { return IsSimpleModel(level.objects.at(placement.object).model); });

        // Every model and every dictionary is read once, however often it is used.
        std::vector<const files::ObjectDefinition*> definitions; // one for each model
        std::unordered_map<std::string_view, std::uint32_t> modelNumbers;
        std::set<std::string> dictionaryNames;
        for (const files::Placement& placement : placements)
        {
            const files::ObjectDefinition& object = level.objects.at(placement.object);
            if (modelNumbers.try_emplace(object.model, static_cast<std::uint32_t>(definitions.size())).second)
            {
                definitions.push_back(&object);
            }
            std::string dictionary = object.textures;
            while (dictionaryNames.insert(dictionary).second)
            {
                const auto parent = level.textureParents.find(dictionary);
                if (parent == level.textureParents.end())
                {
                    break;
                }
                dictionary = parent->second;
            }
        }

        std::vector<files::Model> models(definitions.size());
        World world;
        world.coordinates.resize(definitions.size());
        ReadAll(definitions, archives, workers, "models",
                [](const files::ObjectDefinition* object) { return object->model + ".dff"; },
                [&](std::size_t i, const std::vector<std::byte>& data)
        {
            files::Model model = files::ReadModel(data, definitions[i]->isAnimated ? files::ModelParts::InTheirPlaces
                                                                                   : files::ModelParts::AtTheOrigin);
            const bool hasBars = std::ranges::any_of(model.materials, [](const files::Material& material)
                                                     { return material.hasHoles && IsPatternOfBars(material.texture); });
            if (hasBars)
            {
                for (const files::ModelTriangle& triangle : model.triangles)
                {
                    for (const std::uint32_t corner : triangle.corners)
                    {
                        world.coordinates[i].push_back(model.coordinates[corner]);
                    }
                }
            }
            model.coordinates = std::vector<files::TextureCoordinate>(); // {} would keep the memory
            models[i] = std::move(model);
        });

        const std::vector<std::string> dictionaryList(dictionaryNames.begin(), dictionaryNames.end());
        std::vector<Summaries> summaries(dictionaryList.size());
        ReadAll(dictionaryList, archives, workers, "texture files", [](const std::string& name) { return name + ".txd"; },
                [&](std::size_t i, const std::vector<std::byte>& data)
        {
            for (files::TextureSummary& texture : files::SummarizeTextures(data))
            {
                std::string name = texture.name;
                summaries[i].try_emplace(std::move(name), std::move(texture));
            }
        });
        std::unordered_map<std::string, Summaries> dictionaries;
        for (std::size_t i = 0; i < dictionaryList.size(); ++i)
        {
            dictionaries[dictionaryList[i]] = std::move(summaries[i]);
        }

        // One entry for each texture of a dictionary, because different pictures can have the same name.
        std::map<std::tuple<std::string, std::string, bool>, std::uint32_t> textureNumbers;
        std::unordered_map<std::string, Surface> surfaces;
        std::vector<std::vector<std::uint32_t>> materialTextures(models.size());
        for (std::size_t i = 0; i < models.size(); ++i)
        {
            for (const files::Material& material : models[i].materials)
            {
                const auto [entry, isNew] =
                    textureNumbers.try_emplace({definitions[i]->textures, material.texture, material.hasHoles},
                                               static_cast<std::uint32_t>(world.textures.size()));
                if (isNew)
                {
                    WorldTexture texture;
                    texture.name = material.texture;
                    texture.hasHoles = material.hasHoles;
                    const auto [surface, isUnknown] = surfaces.try_emplace(material.texture);
                    if (isUnknown)
                    {
                        surface->second = SurfaceOf(material.texture);
                    }
                    texture.surface = surface->second;
                    if (const auto* colors = FindTexture(dictionaries, level, definitions[i]->textures, material.texture))
                    {
                        texture.red = colors->red;
                        texture.green = colors->green;
                        texture.blue = colors->blue;
                        texture.opacity = colors->opacity;
                    }
                    world.textures.push_back(std::move(texture));
                }
                materialTextures[i].push_back(entry->second);
            }
        }
        dictionaries.clear();

        std::vector<std::uint32_t> firstCorner;
        std::vector<const files::Placement*> places;
        std::uint32_t corners = 0;
        std::uint32_t faces = 0;
        for (const files::Placement& placement : placements)
        {
            const files::ObjectDefinition& object = level.objects.at(placement.object);
            const std::uint32_t number = modelNumbers.at(object.model);
            const files::Model& model = models[number];
            if (model.triangles.empty())
            {
                continue;
            }
            const auto faceCount = static_cast<std::uint32_t>(model.triangles.size());
            world.objects.push_back({object.model, number, faces, faceCount});
            firstCorner.push_back(corners);
            places.push_back(&placement);
            corners += static_cast<std::uint32_t>(model.corners.size());
            faces += faceCount;
        }
        constexpr std::size_t kMost = std::numeric_limits<std::uint16_t>::max();
        if (world.objects.empty() || world.objects.size() > kMost || world.textures.size() > kMost)
        {
            throw files::FileError("the game has no world, or one that is too large");
        }

        world.corners.resize(corners);
        world.faces.resize(faces);
        world.textureOf.resize(faces);
        world.objectOf.resize(faces);
        workers.ForEach(world.objects.size(), [&](std::size_t i)
        {
            const WorldObject& object = world.objects[i];
            const files::Model& model = models[object.model];
            std::ranges::transform(model.corners, world.corners.begin() + firstCorner[i], Place(*places[i]));
            for (std::uint32_t t = 0; t < object.faceCount; ++t)
            {
                const files::ModelTriangle& triangle = model.triangles[t];
                const std::uint32_t face = object.firstFace + t;
                for (std::size_t corner = 0; corner < 3; ++corner)
                {
                    world.faces[face][corner] = firstCorner[i] + triangle.corners[corner];
                }
                world.textureOf[face] = static_cast<std::uint16_t>(materialTextures[object.model][triangle.material]);
                world.objectOf[face] = static_cast<std::uint16_t>(i);
            }
        });
        return world;
    }
}
