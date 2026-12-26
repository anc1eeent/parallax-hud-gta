// The blocks of RenderWare files (.dff, .txd): each one has a type, a length and the version that wrote it, and may
// contain other blocks.

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>

#include "core/files/Bytes.h"

namespace parallax::files
{
    enum class BlockType : std::uint32_t
    {
        Struct = 0x01,
        String = 0x02,
        Texture = 0x06,
        Material = 0x07,
        MaterialList = 0x08,
        FrameList = 0x0E,
        Geometry = 0x0F,
        Clump = 0x10,
        Atomic = 0x14,
        TextureNative = 0x15,
        TextureDictionary = 0x16,
        GeometryList = 0x1A,
    };

    struct Block
    {
        BlockType type;
        std::uint32_t version; // such as 0x36003
        Bytes data;
    };

    class BlockReader
    {
    public:
        explicit BlockReader(Bytes data) : reader_(data)
        {
        }

        // Nothing at the end of the data. The archives fill the last piece of a file with zeros, which is an end too.
        std::optional<Block> Next()
        {
            constexpr std::size_t kHeader = 12;
            if (reader_.Left() < kHeader)
            {
                return std::nullopt;
            }
            const auto type = reader_.Read<std::uint32_t>();
            const auto length = reader_.Read<std::uint32_t>();
            const auto library = reader_.Read<std::uint32_t>();
            if (type == 0)
            {
                return std::nullopt;
            }
            // Newer versions keep the number of the build in the lower half.
            const std::uint32_t version = (library & 0xFFFF0000) == 0
                                              ? library << 8
                                              : (((library >> 14) & 0x3FF00) + 0x30000) | ((library >> 16) & 0x3F);
            return Block{static_cast<BlockType>(type), version, reader_.Take(length)};
        }

        // The next block of a type, whatever stands before it. Throws FileError if there is none.
        Block Find(BlockType type)
        {
            while (const std::optional<Block> block = Next())
            {
                if (block->type == type)
                {
                    return *block;
                }
            }
            throw FileError("a part of the file is missing");
        }

    private:
        ByteReader reader_;
    };
}
