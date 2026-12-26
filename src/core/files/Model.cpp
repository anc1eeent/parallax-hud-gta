#include "core/files/Model.h"

#include <algorithm>
#include <cstddef>
#include <optional>
#include <utility>

#include "core/files/RenderWare.h"

namespace parallax::files
{
    namespace
    {
        // A part of a model, before it is put in its place.
        struct Geometry
        {
            std::vector<Vec3> corners;
            std::vector<TextureCoordinate> coordinates;
            std::vector<ModelTriangle> triangles;
            std::vector<Material> materials;
        };

        // The place of a part relative to another one.
        struct Frame
        {
            float axes[3][3];
            float offset[3];
            std::int32_t parent;
            std::uint32_t flags;
        };

        struct GeometryHeader
        {
            std::uint32_t flags;
            std::uint32_t triangleCount;
            std::uint32_t cornerCount;
            std::uint32_t shapeCount; // more than one for faces that move, which only people have
        };

        struct StoredTriangle
        {
            std::uint16_t second;
            std::uint16_t first;
            std::uint16_t material;
            std::uint16_t third;
        };

        std::vector<Frame> ReadFrames(Bytes data)
        {
            ByteReader reader(BlockReader(data).Find(BlockType::Struct).data);
            const auto count = reader.Read<std::uint32_t>();
            return reader.ReadMany<Frame>(count);
        }

        Material ReadMaterial(Bytes data)
        {
            BlockReader blocks(data);
            while (const std::optional<Block> block = blocks.Next())
            {
                if (block->type == BlockType::Texture)
                {
                    BlockReader names(block->data);
                    const std::string texture = FixedName(names.Find(BlockType::String).data);
                    const std::string mask = FixedName(names.Find(BlockType::String).data);
                    return {texture, !mask.empty()};
                }
            }
            return {};
        }

        std::vector<Material> ReadMaterials(Bytes data)
        {
            BlockReader blocks(data);
            ByteReader list(blocks.Find(BlockType::Struct).data);
            const auto count = list.Read<std::uint32_t>();
            std::vector<Material> materials;
            for (const std::int32_t same : list.ReadMany<std::int32_t>(count))
            {
                // A material can be the same as an earlier one, and then only its number is stored.
                materials.push_back(same >= 0 && static_cast<std::size_t>(same) < materials.size()
                                        ? materials[same]
                                        : ReadMaterial(blocks.Find(BlockType::Material).data));
            }
            return materials;
        }

        Geometry ReadGeometry(Bytes data)
        {
            constexpr std::uint32_t kHasCoordinates = 0x04;
            constexpr std::uint32_t kHasColors = 0x08;
            constexpr std::uint32_t kHasTwoSets = 0x80;
            constexpr std::uint32_t kNative = 0x01000000; // in the format of a console
            constexpr std::uint32_t kFirstWithoutLights = 0x34000;

            BlockReader blocks(data);
            const Block main = blocks.Find(BlockType::Struct);
            ByteReader reader(main.data);
            const auto header = reader.Read<GeometryHeader>();
            if ((header.flags & kNative) != 0 || header.shapeCount == 0)
            {
                throw FileError("a model without triangles for the PC");
            }
            if (main.version < kFirstWithoutLights)
            {
                reader.Skip(3 * sizeof(float)); // how the surface reflects light
            }
            if ((header.flags & kHasColors) != 0)
            {
                reader.Skip(sizeof(std::uint32_t) * static_cast<std::size_t>(header.cornerCount));
            }

            Geometry geometry;
            std::uint32_t sets = (header.flags >> 16) & 0xFF;
            if (sets == 0)
            {
                sets = (header.flags & kHasTwoSets) != 0 ? 2 : (header.flags & kHasCoordinates) != 0 ? 1 : 0;
            }
            for (std::uint32_t set = 0; set < sets; ++set)
            {
                std::vector<TextureCoordinate> coordinates = reader.ReadMany<TextureCoordinate>(header.cornerCount);
                if (set == 0)
                {
                    geometry.coordinates = std::move(coordinates);
                }
            }
            geometry.coordinates.resize(header.cornerCount);

            const std::vector<StoredTriangle> triangles = reader.ReadMany<StoredTriangle>(header.triangleCount);
            reader.Skip(4 * sizeof(float) + 2 * sizeof(std::uint32_t)); // a sphere around the shape, and what it has
            geometry.corners = reader.ReadMany<Vec3>(header.cornerCount);
            geometry.materials = ReadMaterials(blocks.Find(BlockType::MaterialList).data);

            geometry.triangles.reserve(triangles.size());
            for (const StoredTriangle& triangle : triangles)
            {
                if (std::max({triangle.first, triangle.second, triangle.third}) >= header.cornerCount ||
                    triangle.material >= geometry.materials.size())
                {
                    throw FileError("a triangle with a corner that doesn't exist");
                }
                geometry.triangles.push_back(
                    {{triangle.first, triangle.second, triangle.third}, triangle.material});
            }
            return geometry;
        }

        Vec3 PutInPlace(Vec3 point, const std::vector<Frame>& frames, std::size_t index)
        {
            // A damaged file could lead in a circle, so there are no more steps than frames.
            for (std::size_t step = 0; step < frames.size() && index < frames.size(); ++step)
            {
                const Frame& frame = frames[index];
                const auto& [right, forward, up] = frame.axes;
                point = {point.x * right[0] + point.y * forward[0] + point.z * up[0] + frame.offset[0],
                         point.x * right[1] + point.y * forward[1] + point.z * up[1] + frame.offset[1],
                         point.x * right[2] + point.y * forward[2] + point.z * up[2] + frame.offset[2]};
                index = static_cast<std::size_t>(frame.parent);
            }
            return point;
        }

        void Append(Model& model, const Geometry& geometry, const std::vector<Frame>& frames, std::size_t frame)
        {
            const auto firstCorner = static_cast<std::uint32_t>(model.corners.size());
            const auto firstMaterial = static_cast<std::uint32_t>(model.materials.size());
            for (const Vec3& corner : geometry.corners)
            {
                model.corners.push_back(PutInPlace(corner, frames, frame));
            }
            model.coordinates.insert(model.coordinates.end(), geometry.coordinates.begin(), geometry.coordinates.end());
            for (ModelTriangle triangle : geometry.triangles)
            {
                for (std::uint32_t& corner : triangle.corners)
                {
                    corner += firstCorner;
                }
                triangle.material += firstMaterial;
                model.triangles.push_back(triangle);
            }
            model.materials.insert(model.materials.end(), geometry.materials.begin(), geometry.materials.end());
        }

        void ReadClump(Bytes data, ModelParts parts, Model& model)
        {
            std::vector<Frame> frames;
            std::vector<Geometry> geometries;
            BlockReader blocks(data);
            while (const std::optional<Block> block = blocks.Next())
            {
                if (block->type == BlockType::FrameList && parts == ModelParts::InTheirPlaces)
                {
                    frames = ReadFrames(block->data);
                }
                else if (block->type == BlockType::GeometryList)
                {
                    BlockReader list(block->data);
                    while (const std::optional<Block> part = list.Next())
                    {
                        if (part->type == BlockType::Geometry)
                        {
                            geometries.push_back(ReadGeometry(part->data));
                        }
                    }
                }
                else if (block->type == BlockType::Atomic)
                {
                    ByteReader atomic(BlockReader(block->data).Find(BlockType::Struct).data);
                    const auto frame = atomic.Read<std::uint32_t>();
                    const auto geometry = atomic.Read<std::uint32_t>();
                    if (geometry >= geometries.size())
                    {
                        throw FileError("a part of the model doesn't exist");
                    }
                    Append(model, geometries[geometry], frames, frame);
                }
            }
        }
    }

    Model ReadModel(Bytes data, ModelParts parts)
    {
        Model model;
        BlockReader blocks(data);
        while (const std::optional<Block> block = blocks.Next())
        {
            if (block->type == BlockType::Clump)
            {
                ReadClump(block->data, parts, model);
            }
        }
        return model;
    }
}
