#include "core/files/Level.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <set>
#include <tuple>
#include <utility>

#include "core/Log.h"
#include "core/files/TextTable.h"

namespace parallax::files
{
    namespace
    {
        constexpr std::string_view kList = "data/gta.dat";

        // Windows finds a file by its name in any case. Slashes work there, and on other systems too.
        std::filesystem::path GamePath(const std::filesystem::path& game, std::string_view name)
        {
            std::string path = Lower(name);
            std::ranges::replace(path, '\\', '/');
            return game / path;
        }

        // Calls use(kind, path) for every line of gta.dat, such as IDE DATA\MAPS\LA\LAn.IDE.
        template <typename Use>
        void ForEachFile(const std::filesystem::path& game, Use&& use)
        {
            std::vector<std::string_view> fields;
            ForEachLine(ReadText(GamePath(game, kList)), [&](std::string_view line)
            {
                SplitFields(line, fields);
                if (fields.size() >= 2)
                {
                    use(Lower(fields[0]), GamePath(game, fields[1]));
                }
            });
        }

        // The structures of the binary placement files.
        struct BinaryHeader
        {
            char magic[4];
            std::uint32_t objectCount;
            std::uint32_t otherCounts[5];
            std::uint32_t objectOffset;
        };

        struct BinaryObject
        {
            float position[3];
            float rotation[4];
            std::int32_t object;
            std::int32_t interior;
            std::int32_t simpleModel; // which other placement replaces it far away
        };
    }

    void Archives::Add(const std::filesystem::path& path)
    {
        archives_.push_back(std::make_unique<Archive>(path));
    }

    bool Archives::Has(std::string_view name) const
    {
        return std::ranges::any_of(archives_, [&](const auto& archive) { return archive->Find(name) != nullptr; });
    }

    std::vector<std::byte> Archives::Read(std::string_view name) const
    {
        for (const auto& archive : archives_)
        {
            if (const Archive::Entry* entry = archive->Find(name))
            {
                return archive->Read(*entry);
            }
        }
        throw FileError(std::string(name) + " is in none of the archives");
    }

    std::uint64_t Archives::Place(std::string_view name) const
    {
        for (std::size_t i = 0; i < archives_.size(); ++i)
        {
            if (const Archive::Entry* entry = archives_[i]->Find(name))
            {
                return (static_cast<std::uint64_t>(i) << 32) | entry->offset;
            }
        }
        return ~0ull;
    }

    std::vector<std::string> Archives::Names(std::string_view part) const
    {
        std::set<std::string> names;
        for (const auto& archive : archives_)
        {
            for (const Archive::Entry& entry : archive->Entries())
            {
                if (entry.name.contains(part))
                {
                    names.insert(entry.name);
                }
            }
        }
        return {names.begin(), names.end()};
    }

    std::vector<std::filesystem::path> LevelFiles(const std::filesystem::path& game)
    {
        std::vector<std::filesystem::path> files{GamePath(game, kList), GamePath(game, "models/gta3.img")};
        try
        {
            ForEachFile(game, [&files](std::string_view, const std::filesystem::path& path) { files.push_back(path); });
        }
        catch (const FileError&)
        {
            return {};
        }
        return files;
    }

    void AddArchives(Archives& archives, const std::filesystem::path& game)
    {
        archives.Add(GamePath(game, "models/gta3.img"));
        std::vector<std::filesystem::path> others{GamePath(game, "models/gta_int.img")};
        ForEachFile(game, [&](std::string_view kind, const std::filesystem::path& path)
        {
            if (kind == "img" || kind == "cdimage")
            {
                others.push_back(path);
            }
        });
        for (const std::filesystem::path& path : others)
        {
            try
            {
                archives.Add(path);
            }
            catch (const FileError& error)
            {
                log::Warning("Map: an archive is left out. {}", error.what());
            }
        }
    }

    void ReadDefinitions(std::string_view text, std::string_view group, Level& level)
    {
        const int damaged = ForEachRow(text, [&](std::string_view section, const Row& row)
        {
            if (section == "txdp")
            {
                level.textureParents[row.Name(0)] = row.Name(1);
                return;
            }
            const bool timed = section == "tobj";
            if (section != "objs" && section != "anim" && !timed)
            {
                return;
            }
            // The last fields are always the flags, and for the timed objects the hours after them. What stands between
            // is how far one sees the object, one or several numbers.
            const std::size_t last = row.Size() - 1;
            ObjectDefinition object;
            object.model = row.Name(1);
            object.textures = row.Name(2);
            object.group = Lower(group);
            object.isAnimated = section == "anim";
            object.flags = static_cast<std::uint32_t>(row.Integer(timed ? last - 2 : last));
            if (timed)
            {
                object.hours = Hours{row.Integer(last - 1), row.Integer(last)};
            }
            level.objects[row.Integer(0)] = std::move(object);
        });
        if (damaged > 0)
        {
            log::Warning("Map: {} rows of {}.ide can't be understood", damaged, group);
        }
    }

    void ReadPlacements(std::string_view text, Level& level)
    {
        const int damaged = ForEachRow(text, [&](std::string_view section, const Row& row)
        {
            if (section == "inst")
            {
                Placement placement;
                placement.object = row.Integer(0);
                placement.interior = row.Integer(2);
                placement.position = {row.Number(3), row.Number(4), row.Number(5)};
                placement.rotation = {row.Number(6), row.Number(7), row.Number(8), row.Number(9)};
                level.placements.push_back(placement);
            }
            else if (section == "enex")
            {
                level.entrances.push_back({{row.Number(0), row.Number(1), row.Number(2)}, row.Name(13)});
            }
        });
        if (damaged > 0)
        {
            log::Warning("Map: {} rows of a placement file can't be understood", damaged);
        }
    }

    void ReadBinaryPlacements(Bytes data, Level& level)
    {
        const auto header = ByteReader(data).Read<BinaryHeader>();
        if (std::memcmp(header.magic, "bnry", sizeof(header.magic)) != 0)
        {
            throw FileError("not a binary placement file");
        }
        ByteReader reader(data);
        reader.Skip(header.objectOffset);
        for (const BinaryObject& object : reader.ReadMany<BinaryObject>(header.objectCount))
        {
            const auto& [x, y, z] = object.position;
            const auto& [rx, ry, rz, rw] = object.rotation;
            level.placements.push_back({object.object, {x, y, z}, {rx, ry, rz, rw}, object.interior});
        }
    }

    Level ReadLevel(const std::filesystem::path& game, const Archives& archives)
    {
        Level level;
        ForEachFile(game, [&](std::string_view kind, const std::filesystem::path& path)
        {
            if (kind != "ide" && kind != "ipl")
            {
                return;
            }
            try
            {
                const std::string text = ReadText(path);
                if (kind == "ide")
                {
                    ReadDefinitions(text, path.stem().string(), level);
                }
                else
                {
                    ReadPlacements(text, level);
                }
            }
            catch (const FileError& error)
            {
                log::Warning("Map: a file of the world is left out. {}", error.what());
            }
        });
        // Placement files without "_stream" in their names belong to missions: the game shows them only for a while.
        for (const std::string& name : archives.Names(".ipl"))
        {
            if (!name.contains("_stream"))
            {
                continue;
            }
            try
            {
                ReadBinaryPlacements(archives.Read(name), level);
            }
            catch (const FileError& error)
            {
                log::Warning("Map: {} is left out: {}", name, error.what());
            }
        }
        return level;
    }

    std::vector<Placement> OutdoorPlacements(const Level& level, int hour, std::span<const std::string_view> leftOut)
    {
        // The interiors of houses lie high above the map, and so do a few objects of missions.
        constexpr float kSky = 800.0f;
        // World 13 is a part of the outside that the game shows in every world.
        constexpr int kEveryWorld = 13;

        std::vector<Placement> result;
        std::set<std::tuple<int, int, int, int>> seen;
        const auto tenths = [](float value) { return static_cast<int>(std::lround(value * 10.0f)); };
        for (const Placement& placement : level.placements)
        {
            const auto found = level.objects.find(placement.object);
            const int world = placement.interior & 0xFF;
            if (found == level.objects.end() || (world != 0 && world != kEveryWorld) || placement.position.z > kSky)
            {
                continue;
            }
            const ObjectDefinition& object = found->second;
            if ((object.hours && !object.hours->Contain(hour)) || std::ranges::contains(leftOut, object.group))
            {
                continue;
            }
            const Vec3& at = placement.position;
            if (seen.emplace(placement.object, tenths(at.x), tenths(at.y), tenths(at.z)).second)
            {
                result.push_back(placement);
            }
        }
        return result;
    }
}
