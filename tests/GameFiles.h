// Writes small files in the formats of the game. The tests make all of their files this way: files of the game itself
// must not be in the repository.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

#include "core/Vec3.h"

namespace parallax::test
{
    using Data = std::vector<std::byte>;

    // A folder for the files of one test. It goes away with everything in it.
    class Folder
    {
    public:
        Folder();
        ~Folder();
        Folder(const Folder&) = delete;
        Folder& operator=(const Folder&) = delete;

        const std::filesystem::path& Path() const
        {
            return path_;
        }

        // Makes the folders on the way to the file too.
        std::filesystem::path Write(std::string_view name, const Data& data) const;
        std::filesystem::path Write(std::string_view name, std::string_view text) const;

    private:
        std::filesystem::path path_;
    };

    // Collects numbers and structures one after another.
    class DataWriter
    {
    public:
        template <typename T>
        DataWriter& Add(const T& value)
        {
            const auto* bytes = reinterpret_cast<const std::byte*>(&value);
            data_.insert(data_.end(), bytes, bytes + sizeof(T));
            return *this;
        }

        DataWriter& AddData(const Data& data);
        DataWriter& AddName(std::string_view name, std::size_t length); // fills the rest with zeros

        const Data& Get() const
        {
            return data_;
        }

    private:
        Data data_;
    };

    // --- Archives (.img) ---

    struct ArchiveFile
    {
        std::string name;
        Data data;
    };

    Data MakeArchive(const std::vector<ArchiveFile>& files);

    // --- Models (.dff) ---

    struct Face
    {
        std::array<std::uint16_t, 3> corners;
        std::uint16_t material = 0;
    };

    struct Shape
    {
        std::vector<Vec3> corners;
        std::vector<Face> faces;
        std::vector<std::string> textures; // one material for each
        std::string mask;                  // of the first texture, for one with holes

        // Four corners around a rectangle.
        void AddQuad(const Vec3& a, const Vec3& b, const Vec3& c, const Vec3& d, std::uint16_t material);
        void AddBox(const Vec3& low, const Vec3& high, std::uint16_t material);
    };

    // `offset` is the place of the shape in the model's own list of frames.
    Data MakeModel(const Shape& shape, const Vec3& offset = {});

    // --- Textures (.txd) ---

    struct Picture
    {
        std::string name;
        std::uint32_t side = 4;
        std::uint32_t color = 0xFF808080; // 0xAARRGGBB
        bool hasHoles = false;            // every second column is empty
    };

    Data MakeTextures(const std::vector<Picture>& pictures);

    // --- Roads (nodes*.dat) ---

    // Roads through all nodes, each one linked with the next. All of them have to lie in the square with this number.
    Data MakeRoads(std::uint16_t square, const std::vector<Vec3>& nodes, int lanesForth, int lanesBack);

    // The number of the square of the game's path files that a place lies in.
    std::uint16_t SquareOf(const Vec3& place);
}
