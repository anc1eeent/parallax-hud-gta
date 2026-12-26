#include "GameFiles.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <format>
#include <fstream>
#include <system_error>

namespace parallax::test
{
    namespace
    {
        constexpr std::uint32_t kVersion = 0x1803FFFF; // of RenderWare, as San Andreas has it

        Data MakeBlock(std::uint32_t type, const Data& content)
        {
            DataWriter block;
            block.Add(type).Add(static_cast<std::uint32_t>(content.size())).Add(kVersion).AddData(content);
            return block.Get();
        }

        Data Join(const std::vector<Data>& parts)
        {
            Data result;
            for (const Data& part : parts)
            {
                result.insert(result.end(), part.begin(), part.end());
            }
            return result;
        }

        Data MakeString(std::string_view text)
        {
            DataWriter writer;
            writer.AddName(text, (text.size() / 4 + 1) * 4);
            return MakeBlock(0x02, writer.Get());
        }

        Data MakeStruct(const DataWriter& writer)
        {
            return MakeBlock(0x01, writer.Get());
        }

        Data MakeMaterial(const std::string& texture, const std::string& mask)
        {
            DataWriter color;
            color.Add(std::uint32_t{0}).Add(0xFFFFFFFFu).Add(std::uint32_t{0}).Add(std::uint32_t{1});
            color.Add(1.0f).Add(1.0f).Add(1.0f);
            DataWriter filter;
            filter.Add(std::uint32_t{0x1106});
            const Data name = MakeBlock(0x06, Join({MakeStruct(filter), MakeString(texture), MakeString(mask)}));
            return MakeBlock(0x07, Join({MakeStruct(color), name}));
        }

        Data MakeGeometry(const Shape& shape)
        {
            constexpr std::uint32_t kCoordinates = 0x04;
            DataWriter writer;
            writer.Add(kCoordinates | 1u << 16)
                .Add(static_cast<std::uint32_t>(shape.faces.size()))
                .Add(static_cast<std::uint32_t>(shape.corners.size()))
                .Add(std::uint32_t{1});
            for (const Vec3& corner : shape.corners)
            {
                writer.Add(corner.x * 0.5f).Add(corner.z * 0.5f);
            }
            for (const Face& face : shape.faces)
            {
                writer.Add(face.corners[1]).Add(face.corners[0]).Add(face.material).Add(face.corners[2]);
            }
            writer.Add(0.0f).Add(0.0f).Add(0.0f).Add(1000.0f).Add(std::uint32_t{1}).Add(std::uint32_t{0});
            for (const Vec3& corner : shape.corners)
            {
                writer.Add(corner);
            }

            DataWriter list;
            list.Add(static_cast<std::uint32_t>(shape.textures.size()));
            std::vector<Data> materials;
            for (std::size_t i = 0; i < shape.textures.size(); ++i)
            {
                list.Add(std::int32_t{-1});
                materials.push_back(MakeMaterial(shape.textures[i], i == 0 ? shape.mask : std::string()));
            }
            return MakeBlock(0x0F, Join({MakeStruct(writer), MakeBlock(0x08, Join({MakeStruct(list), Join(materials)}))}));
        }
    }

    Folder::Folder()
    {
        static std::atomic<int> count = 0;
        const auto time = std::chrono::steady_clock::now().time_since_epoch().count();
        path_ = std::filesystem::temp_directory_path() / std::format("parallax-test-{}-{}", time, count++);
        std::filesystem::create_directories(path_);
    }

    Folder::~Folder()
    {
        std::error_code error;
        std::filesystem::remove_all(path_, error);
    }

    std::filesystem::path Folder::Write(std::string_view name, const Data& data) const
    {
        const std::filesystem::path path = path_ / name;
        std::filesystem::create_directories(path.parent_path());
        std::ofstream(path, std::ios::binary)
            .write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
        return path;
    }

    std::filesystem::path Folder::Write(std::string_view name, std::string_view text) const
    {
        const auto* bytes = reinterpret_cast<const std::byte*>(text.data());
        return Write(name, Data(bytes, bytes + text.size()));
    }

    DataWriter& DataWriter::AddData(const Data& data)
    {
        data_.insert(data_.end(), data.begin(), data.end());
        return *this;
    }

    DataWriter& DataWriter::AddName(std::string_view name, std::size_t length)
    {
        for (std::size_t i = 0; i < length; ++i)
        {
            Add(i < name.size() ? name[i] : '\0');
        }
        return *this;
    }

    Data MakeArchive(const std::vector<ArchiveFile>& files)
    {
        constexpr std::size_t kBlock = 2048;
        const auto blocks = [](std::size_t bytes) { return (bytes + kBlock - 1) / kBlock; };
        DataWriter list;
        list.AddName("VER2", 4).Add(static_cast<std::uint32_t>(files.size()));
        std::size_t next = blocks(8 + 32 * files.size());
        for (const ArchiveFile& file : files)
        {
            const std::size_t size = blocks(file.data.size());
            list.Add(static_cast<std::uint32_t>(next)).Add(static_cast<std::uint16_t>(size)).Add(std::uint16_t{0});
            list.AddName(file.name, 24);
            next += size;
        }
        Data archive = list.Get();
        archive.resize(blocks(archive.size()) * kBlock);
        for (const ArchiveFile& file : files)
        {
            archive.insert(archive.end(), file.data.begin(), file.data.end());
            archive.resize(blocks(archive.size()) * kBlock);
        }
        return archive;
    }

    void Shape::AddQuad(const Vec3& a, const Vec3& b, const Vec3& c, const Vec3& d, std::uint16_t material)
    {
        const auto first = static_cast<std::uint16_t>(corners.size());
        corners.insert(corners.end(), {a, b, c, d});
        const auto at = [first](int i) { return static_cast<std::uint16_t>(first + i); };
        faces.push_back({{at(0), at(1), at(2)}, material});
        faces.push_back({{at(0), at(2), at(3)}, material});
    }

    void Shape::AddBox(const Vec3& low, const Vec3& high, std::uint16_t material)
    {
        const auto corner = [&](int x, int y, int z)
        { return Vec3{x != 0 ? high.x : low.x, y != 0 ? high.y : low.y, z != 0 ? high.z : low.z}; };
        AddQuad(corner(0, 0, 1), corner(1, 0, 1), corner(1, 1, 1), corner(0, 1, 1), material);
        AddQuad(corner(0, 0, 0), corner(1, 0, 0), corner(1, 0, 1), corner(0, 0, 1), material);
        AddQuad(corner(1, 0, 0), corner(1, 1, 0), corner(1, 1, 1), corner(1, 0, 1), material);
        AddQuad(corner(1, 1, 0), corner(0, 1, 0), corner(0, 1, 1), corner(1, 1, 1), material);
        AddQuad(corner(0, 1, 0), corner(0, 0, 0), corner(0, 0, 1), corner(0, 1, 1), material);
    }

    Data MakeModel(const Shape& shape, const Vec3& offset)
    {
        DataWriter clump;
        clump.Add(std::uint32_t{1}).Add(std::uint32_t{0}).Add(std::uint32_t{0});
        DataWriter frames;
        frames.Add(std::uint32_t{1});
        for (const float value : {1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f})
        {
            frames.Add(value);
        }
        frames.Add(offset).Add(std::int32_t{-1}).Add(std::uint32_t{0});
        DataWriter geometries;
        geometries.Add(std::uint32_t{1});
        DataWriter atomic;
        atomic.Add(std::uint32_t{0}).Add(std::uint32_t{0}).Add(std::uint32_t{5}).Add(std::uint32_t{0});
        return MakeBlock(0x10, Join({MakeStruct(clump), MakeBlock(0x0E, MakeStruct(frames)),
                                     MakeBlock(0x1A, Join({MakeStruct(geometries), MakeGeometry(shape)})),
                                     MakeBlock(0x14, MakeStruct(atomic))}));
    }

    Data MakeTextures(const std::vector<Picture>& pictures)
    {
        DataWriter count;
        count.Add(static_cast<std::uint16_t>(pictures.size())).Add(std::uint16_t{0});
        std::vector<Data> parts{MakeStruct(count)};
        for (const Picture& picture : pictures)
        {
            constexpr std::uint32_t kFormat8888 = 0x0500;
            constexpr std::uint32_t kWithOpacity = 21; // D3DFMT_A8R8G8B8
            const auto side = static_cast<std::uint16_t>(picture.side);
            DataWriter native;
            native.Add(std::uint32_t{9}).Add(std::uint32_t{0x1106});
            native.AddName(picture.name, 32).AddName(picture.hasHoles ? picture.name + "a" : "", 32);
            native.Add(kFormat8888).Add(kWithOpacity).Add(side).Add(side);
            native.Add(std::uint8_t{32}).Add(std::uint8_t{1}).Add(std::uint8_t{4}).Add(std::uint8_t{1});
            native.Add(picture.side * picture.side * 4);
            for (std::uint32_t i = 0; i < picture.side * picture.side; ++i)
            {
                native.Add(picture.hasHoles && i % 2 == 1 ? picture.color & 0x00FFFFFF : picture.color);
            }
            parts.push_back(MakeBlock(0x15, MakeStruct(native)));
        }
        return MakeBlock(0x16, Join(parts));
    }

    std::uint16_t SquareOf(const Vec3& place)
    {
        const auto cell = [](float value) { return std::clamp(static_cast<int>(std::floor((value + 3000.0f) / 750.0f)), 0, 7); };
        return static_cast<std::uint16_t>(cell(place.y) * 8 + cell(place.x));
    }

    Data MakeRoads(std::uint16_t square, const std::vector<Vec3>& nodes, int lanesForth, int lanesBack)
    {
        struct Link
        {
            std::size_t node;
            std::uint16_t lanes; // the number of its lane node
        };
        const std::size_t count = nodes.size();
        const std::size_t laneCount = count - 1; // one between each node and the next
        std::vector<std::vector<Link>> links(count);
        for (std::size_t i = 0; i < laneCount; ++i)
        {
            links[i].push_back({i + 1, static_cast<std::uint16_t>(i)});
            links[i + 1].push_back({i, static_cast<std::uint16_t>(i)});
        }

        DataWriter file;
        const auto linkCount = static_cast<std::uint32_t>(2 * laneCount);
        file.Add(static_cast<std::uint32_t>(count)).Add(static_cast<std::uint32_t>(count)).Add(std::uint32_t{0});
        file.Add(static_cast<std::uint32_t>(laneCount)).Add(linkCount);
        std::uint16_t firstLink = 0;
        for (std::size_t i = 0; i < count; ++i)
        {
            const auto eighths = [](float value) { return static_cast<std::int16_t>(std::lround(value * 8.0f)); };
            file.Add(std::uint32_t{0}).Add(std::uint32_t{0});
            file.Add(eighths(nodes[i].x)).Add(eighths(nodes[i].y)).Add(eighths(nodes[i].z)).Add(std::int16_t{0x7FFE});
            file.Add(firstLink).Add(square).Add(static_cast<std::uint16_t>(i)).Add(std::uint8_t{0}).Add(std::uint8_t{1});
            file.Add(static_cast<std::uint32_t>(links[i].size()));
            firstLink = static_cast<std::uint16_t>(firstLink + links[i].size());
        }
        for (std::size_t i = 0; i < laneCount; ++i)
        {
            // It belongs to the second node: the lanes "to it" lead forth.
            const auto eighths = [](float value) { return static_cast<std::int16_t>(std::lround(value * 8.0f)); };
            file.Add(eighths((nodes[i].x + nodes[i + 1].x) / 2.0f)).Add(eighths((nodes[i].y + nodes[i + 1].y) / 2.0f));
            file.Add(square).Add(static_cast<std::uint16_t>(i + 1)).Add(std::int8_t{100}).Add(std::int8_t{0});
            file.Add(std::uint8_t{0}).Add(static_cast<std::uint8_t>(lanesForth | lanesBack << 3)).Add(std::uint16_t{0});
        }
        for (const std::vector<Link>& own : links)
        {
            for (const Link& link : own)
            {
                file.Add(square).Add(static_cast<std::uint16_t>(link.node));
            }
        }
        file.AddData(Data(768));
        for (const std::vector<Link>& own : links)
        {
            for (const Link& link : own)
            {
                file.Add(static_cast<std::uint16_t>(square << 10 | link.lanes));
            }
        }
        return file.Get();
    }
}
