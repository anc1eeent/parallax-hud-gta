// What stands where in the world of the game.
//
// data/gta.dat names the definition files (.ide), which say what objects there are, and the placement files (.ipl), which
// say where they stand. Most placements lie as binary files in the archives and belong to one of the text files.

#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "core/Vec3.h"
#include "core/files/Archive.h"
#include "core/files/Bytes.h"

namespace parallax::files
{
    // All archives of the game. A file that is in several of them is taken from the first, as the game does.
    class Archives
    {
    public:
        void Add(const std::filesystem::path& path);

        bool Has(std::string_view name) const;

        // Throws FileError if there is no such file.
        std::vector<std::byte> Read(std::string_view name) const;

        // Where a file lies, for reading many of them in the order of the disk. Files that are missing come last.
        std::uint64_t Place(std::string_view name) const;

        // The names of all files that contain a text.
        std::vector<std::string> Names(std::string_view part) const;

    private:
        std::vector<std::unique_ptr<Archive>> archives_;
    };

    // Some objects are only there for a part of the day, such as lit windows.
    struct Hours
    {
        int on = 0;
        int off = 24;

        bool Contain(int hour) const
        {
            return on < off ? hour >= on && hour < off : hour >= on || hour < off;
        }
    };

    struct ObjectDefinition
    {
        std::string model;    // <model>.dff in an archive
        std::string textures; // <textures>.txd
        std::string group;    // the name of the definition file, such as "vegepart"
        std::uint32_t flags = 0;
        bool isAnimated = false; // its parts move, such as the wheel of a windmill
        std::optional<Hours> hours;
    };

    struct Placement
    {
        int object = 0;
        Vec3 position;
        Quaternion rotation;
        int interior = 0;
    };

    // A door that leads the player somewhere else.
    struct Entrance
    {
        Vec3 position;
        std::string name;
    };

    struct Level
    {
        std::unordered_map<int, ObjectDefinition> objects;
        std::unordered_map<std::string, std::string> textureParents; // where a dictionary borrows textures
        std::vector<Placement> placements;
        std::vector<Entrance> entrances;
    };

    // Opens the archives of a game folder: models/gta3.img, and all that its gta.dat names. Throws FileError if the first
    // one is missing.
    void AddArchives(Archives& archives, const std::filesystem::path& game);

    // The files that decide what stands where. If one of them changes, the world has changed. Empty without gta.dat.
    std::vector<std::filesystem::path> LevelFiles(const std::filesystem::path& game);

    // Reads everything that gta.dat names. Files that are missing or damaged are left out with a warning in the log;
    // without gta.dat it throws FileError.
    Level ReadLevel(const std::filesystem::path& game, const Archives& archives);

    // The parts of ReadLevel, for one file each.
    void ReadDefinitions(std::string_view text, std::string_view group, Level& level);
    void ReadPlacements(std::string_view text, Level& level);
    void ReadBinaryPlacements(Bytes data, Level& level);

    // The placements that one sees from above at an hour of the day: not inside of houses, not up in the sky, each only
    // once, and without the groups in `leftOut`.
    std::vector<Placement> OutdoorPlacements(const Level& level, int hour, std::span<const std::string_view> leftOut);
}
