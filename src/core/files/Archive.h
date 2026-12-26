// The archives of the game (.img): thousands of models, textures and other files in one.
//
// Only version 2 of the format is read, the one of San Andreas: a list of names and places at the start,
// then the files themselves in blocks of 2048 bytes.

#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace parallax::files
{
    class Archive
    {
    public:
        struct Entry
        {
            std::string name; // in lower case, with its extension
            std::uint32_t offset = 0; // in blocks
            std::uint32_t blocks = 0;
        };

        // Throws FileError if the file can't be read or is no such archive.
        explicit Archive(const std::filesystem::path& path);

        const std::vector<Entry>& Entries() const
        {
            return entries_;
        }

        const Entry* Find(std::string_view name) const;

        // Can be called by several threads at once: they wait for each other, because a hard disk is the fastest
        // when it reads one thing at a time.
        std::vector<std::byte> Read(const Entry& entry) const;

    private:
        std::filesystem::path path_;
        std::vector<Entry> entries_;
        std::unordered_map<std::string, std::size_t> byName_;
        mutable std::mutex mutex_;
        mutable std::ifstream file_;
    };

    // Reads a whole file. Throws FileError if that is not possible.
    std::vector<std::byte> ReadFile(const std::filesystem::path& path);
    std::string ReadText(const std::filesystem::path& path);
}
