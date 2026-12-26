#include "SceneReader.h"

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <stdexcept>
#include <type_traits>
#include <utility>

namespace parallax::test
{
    namespace
    {
        class Reader
        {
        public:
            explicit Reader(const std::string& data) : data_(data)
            {
            }

            template <typename T>
            T One()
            {
                return Many<T>(1)[0];
            }

            template <typename T>
            std::vector<T> Many(std::size_t count)
            {
                static_assert(std::is_trivially_copyable_v<T>);
                if (count > (data_.size() - at_) / sizeof(T))
                {
                    throw std::runtime_error("the scene file ends early");
                }
                std::vector<T> values(count);
                std::memcpy(values.data(), data_.data() + at_, count * sizeof(T));
                at_ += count * sizeof(T);
                return values;
            }

            template <typename T>
            bake::Grid<T> Square(std::uint32_t side)
            {
                bake::Grid<T> grid(static_cast<int>(side), static_cast<int>(side));
                const std::vector<T> values = Many<T>(grid.Size());
                std::copy(values.begin(), values.end(), grid.Data());
                return grid;
            }

            std::vector<bake::Grid<std::uint8_t>> Picture()
            {
                const auto header = One<map::PictureHeader>();
                std::vector<bake::Grid<std::uint8_t>> levels;
                for (std::uint32_t level = 0; level < header.levels; ++level)
                {
                    levels.push_back(Square<std::uint8_t>(header.size >> level));
                }
                if (header.format != 1 || levels.empty() || levels.back().Width() != 1)
                {
                    throw std::runtime_error("a picture without all of its levels");
                }
                return levels;
            }

            void Expect(const char* name)
            {
                const std::vector<char> found = Many<char>(4);
                if (std::memcmp(found.data(), name, 4) != 0)
                {
                    throw std::runtime_error("a part of the scene file is missing");
                }
            }

            bool IsAtEnd() const
            {
                return at_ == data_.size();
            }

        private:
            const std::string& data_;
            std::size_t at_ = 0;
        };
    }

    Scene ReadScene(const std::string& data)
    {
        Reader reader(data);
        Scene scene{};
        scene.header = reader.One<map::FileHeader>();
        if (std::memcmp(scene.header.magic, map::kSceneMagic, 4) != 0 || scene.header.version != map::kSceneVersion)
        {
            throw std::runtime_error("not a scene file");
        }
        scene.ground = reader.Square<float>(scene.header.gridSide);
        scene.obstacles = reader.Square<float>(scene.header.gridSide);
        scene.light = reader.Picture();
        for (std::uint32_t i = 0; i < scene.header.tileCount; ++i)
        {
            Tile tile{};
            tile.header = reader.One<map::TileHeader>();
            tile.parts = reader.Many<map::Part>(tile.header.partCount);
            tile.vertices = reader.Many<map::Vertex>(tile.header.vertexCount);
            tile.indices = reader.Many<std::uint16_t>(tile.header.indexCount);
            scene.tiles.push_back(std::move(tile));
        }
        const auto patterns = reader.One<std::uint32_t>();
        for (std::uint32_t i = 0; i < patterns; ++i)
        {
            scene.patterns.push_back(reader.Picture().front());
        }
        const auto places = reader.One<std::uint32_t>();
        for (std::uint32_t i = 0; i < places; ++i)
        {
            BarTile tile{};
            tile.header = reader.One<map::BarHeader>();
            tile.parts = reader.Many<map::BarPart>(tile.header.partCount);
            tile.vertices = reader.Many<map::BarVertex>(tile.header.vertexCount);
            tile.indices = reader.Many<std::uint16_t>(tile.header.indexCount);
            scene.bars.push_back(std::move(tile));
        }
        reader.Expect("SURF");
        const auto grid = reader.One<map::GridHeader>();
        scene.surfaceCell = grid.cell;
        scene.surface = reader.Square<std::int16_t>(grid.side);
        reader.Expect("ROAD");
        const auto roads = reader.One<map::RoadsHeader>();
        scene.junctions = reader.Many<Vec3>(roads.junctionCount);
        scene.roads = reader.Many<map::Road>(roads.roadCount);
        scene.points = reader.Many<Vec3>(roads.pointCount);
        if (!reader.IsAtEnd())
        {
            throw std::runtime_error("the scene file is too long");
        }
        return scene;
    }

    std::size_t Scene::CountTriangles(map::Detail detail, map::Layer layer) const
    {
        std::size_t count = 0;
        for (const Tile& tile : tiles)
        {
            for (const map::Part& part : tile.parts)
            {
                if (part.firstVertex + part.vertexCount > tile.vertices.size() ||
                    part.firstIndex + part.indexCount > tile.indices.size())
                {
                    throw std::runtime_error("a part reaches out of its tile");
                }
                for (std::uint32_t i = 0; i < part.indexCount; ++i)
                {
                    if (tile.indices[part.firstIndex + i] >= part.vertexCount)
                    {
                        throw std::runtime_error("a triangle with a corner that doesn't exist");
                    }
                }
                if (tile.header.detail == detail && part.layer == layer)
                {
                    count += part.indexCount / 3;
                }
            }
        }
        return count;
    }
}
