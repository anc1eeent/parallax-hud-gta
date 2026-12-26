#include "core/files/Textures.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <optional>
#include <span>
#include <utility>

#include "core/files/RenderWare.h"

namespace parallax::files
{
    namespace
    {
        constexpr std::uint32_t FourLetters(char a, char b, char c, char d)
        {
            return static_cast<std::uint8_t>(a) | static_cast<std::uint8_t>(b) << 8 | static_cast<std::uint8_t>(c) << 16 |
                   static_cast<std::uint32_t>(static_cast<std::uint8_t>(d)) << 24;
        }

        constexpr std::uint32_t kDxt1 = FourLetters('D', 'X', 'T', '1');
        constexpr std::uint32_t kDxt3 = FourLetters('D', 'X', 'T', '3');
        constexpr std::uint32_t kDxt5 = FourLetters('D', 'X', 'T', '5');

        struct NativeHeader
        {
            std::uint32_t platform;
            std::uint32_t filter;
            char name[32];
            char mask[32];
            std::uint32_t rasterFormat;
            std::uint32_t pixelFormat;
            std::uint16_t width;
            std::uint16_t height;
            std::uint8_t depth;
            std::uint8_t levels;
            std::uint8_t type;
            std::uint8_t flags;
        };

        struct Color
        {
            int red;
            int green;
            int blue;
        };

        Color Unpack565(std::uint16_t value)
        {
            const int red = value >> 11;
            const int green = (value >> 5) & 63;
            const int blue = value & 31;
            return {(red << 3) | (red >> 2), (green << 2) | (green >> 4), (blue << 3) | (blue >> 2)};
        }

        // The sum of the colors of all points, and of how solid they are.
        struct Sum
        {
            std::uint64_t red = 0;
            std::uint64_t green = 0;
            std::uint64_t blue = 0;
            std::uint64_t opacity = 0;
            std::uint64_t points = 0;
        };

        // The colors of a block of 4 x 4 points: two are stored, the others lie between them.
        void AddColorBlock(ByteReader& block, bool canHaveHoles, Sum& sum)
        {
            const auto first = block.Read<std::uint16_t>();
            const auto second = block.Read<std::uint16_t>();
            const auto choices = block.Read<std::uint32_t>();
            const Color a = Unpack565(first);
            const Color b = Unpack565(second);
            const bool holes = canHaveHoles && first <= second;
            std::array<unsigned, 4> count{};
            for (int i = 0; i < 32; i += 2)
            {
                ++count[(choices >> i) & 3];
            }
            const auto add = [&](std::uint64_t& channel, int x, int y)
            {
                const int third = holes ? (x + y) / 2 : (2 * x + y) / 3;
                const int fourth = holes ? 0 : (x + 2 * y) / 3;
                channel += count[0] * x + count[1] * y + count[2] * third + count[3] * fourth;
            };
            add(sum.red, a.red, b.red);
            add(sum.green, a.green, b.green);
            add(sum.blue, a.blue, b.blue);
            if (canHaveHoles)
            {
                sum.opacity += 255ull * (holes ? 16 - count[3] : 16);
            }
            sum.points += 16;
        }

        // The eight levels of opacity of a DXT5 block.
        std::array<int, 8> OpacityLevels(int first, int second)
        {
            std::array<int, 8> levels{first, second};
            const int steps = first > second ? 7 : 5;
            for (int i = 1; i < steps; ++i)
            {
                levels[i + 1] = ((steps - i) * first + i * second) / steps;
            }
            if (steps == 5)
            {
                levels[6] = 0;
                levels[7] = 255;
            }
            return levels;
        }

        // How solid the 16 points of a block are. Leaves the reader before the colors.
        std::array<std::uint8_t, 16> ReadOpacityBlock(ByteReader& block, std::uint32_t format)
        {
            std::array<std::uint8_t, 16> values{};
            if (format == kDxt3)
            {
                const auto bits = block.Read<std::uint64_t>();
                for (int i = 0; i < 16; ++i)
                {
                    values[i] = static_cast<std::uint8_t>(((bits >> (4 * i)) & 15) * 17);
                }
            }
            else if (format == kDxt5)
            {
                const auto bits = block.Read<std::uint64_t>();
                const std::array<int, 8> levels = OpacityLevels(bits & 255, (bits >> 8) & 255);
                for (int i = 0; i < 16; ++i)
                {
                    values[i] = static_cast<std::uint8_t>(levels[(bits >> (16 + 3 * i)) & 7]);
                }
            }
            return values;
        }

        struct Texture
        {
            NativeHeader header;
            std::uint32_t format; // one of the constants above, or 0 for points of 32 bits
            Bytes level;          // the largest picture
            std::uint32_t width;
            std::uint32_t height;
        };

        std::string TextureName(const NativeHeader& header)
        {
            return FixedName(std::as_bytes(std::span(header.name)));
        }

        std::size_t BlockBytes(std::uint32_t format)
        {
            return format == kDxt1 ? 8 : 16;
        }

        std::size_t LevelBytes(std::uint32_t format, std::uint32_t width, std::uint32_t height)
        {
            return format == 0 ? static_cast<std::size_t>(width) * height * 4
                               : static_cast<std::size_t>((width + 3) / 4) * ((height + 3) / 4) * BlockBytes(format);
        }

        // Calls use(texture) for every texture of a dictionary that can be read. A picture that is only needed for its
        // average color can be a smaller one, as long as its side is not below `enough`.
        template <typename Use>
        void ForEachTexture(Bytes data, std::uint32_t enough, Use&& use)
        {
            constexpr std::uint32_t kHasPalette = 0x2000;
            constexpr std::uint32_t kHasSmallPalette = 0x4000;
            constexpr std::uint32_t kPlainWithOpacity = 21; // D3DFMT_A8R8G8B8
            constexpr std::uint32_t kPlain = 22;            // D3DFMT_X8R8G8B8

            BlockReader blocks(BlockReader(data).Find(BlockType::TextureDictionary).data);
            while (const std::optional<Block> block = blocks.Next())
            {
                if (block->type != BlockType::TextureNative)
                {
                    continue;
                }
                ByteReader reader(BlockReader(block->data).Find(BlockType::Struct).data);
                Texture texture{};
                texture.header = reader.Read<NativeHeader>();
                const NativeHeader& header = texture.header;
                const std::uint32_t pixels = header.pixelFormat;
                if (pixels == kDxt1 || pixels == kDxt3 || pixels == kDxt5)
                {
                    texture.format = pixels;
                }
                else if (pixels == FourLetters('D', 'X', 'T', '2') || pixels == FourLetters('D', 'X', 'T', '4'))
                {
                    texture.format = pixels + (1u << 24); // the same as the next one, but multiplied by its opacity
                }
                else if ((pixels != kPlainWithOpacity && pixels != kPlain) || header.depth != 32 ||
                         (header.rasterFormat & (kHasPalette | kHasSmallPalette)) != 0)
                {
                    continue;
                }
                texture.width = header.width;
                texture.height = header.height;
                texture.level = reader.Take(reader.Read<std::uint32_t>());
                for (int level = 1; level < header.levels && std::min(texture.width, texture.height) / 2 >= enough; ++level)
                {
                    texture.level = reader.Take(reader.Read<std::uint32_t>());
                    texture.width /= 2;
                    texture.height /= 2;
                }
                if (texture.level.size() < LevelBytes(texture.format, texture.width, texture.height))
                {
                    throw FileError("a texture ends early");
                }
                use(std::as_const(texture));
            }
        }

        Sum AddUp(const Texture& texture)
        {
            Sum sum;
            ByteReader reader(texture.level);
            if (texture.format == 0)
            {
                for (std::size_t i = static_cast<std::size_t>(texture.width) * texture.height; i > 0; --i)
                {
                    const auto pixel = reader.Read<std::uint32_t>();
                    sum.blue += pixel & 255;
                    sum.green += (pixel >> 8) & 255;
                    sum.red += (pixel >> 16) & 255;
                    sum.opacity += pixel >> 24;
                    ++sum.points;
                }
                return sum;
            }
            const std::size_t size = BlockBytes(texture.format);
            for (std::size_t i = LevelBytes(texture.format, texture.width, texture.height) / size; i > 0; --i)
            {
                if (texture.format != kDxt1)
                {
                    for (const std::uint8_t value : ReadOpacityBlock(reader, texture.format))
                    {
                        sum.opacity += value;
                    }
                }
                AddColorBlock(reader, texture.format == kDxt1, sum);
            }
            return sum;
        }
    }

    std::vector<TextureSummary> SummarizeTextures(Bytes data)
    {
        constexpr std::uint32_t kEnough = 32;
        std::vector<TextureSummary> result;
        ForEachTexture(data, kEnough, [&](const Texture& texture)
        {
            const Sum sum = AddUp(texture);
            if (sum.points == 0)
            {
                return;
            }
            const auto average = [&](std::uint64_t total)
            { return static_cast<float>(static_cast<double>(total) / static_cast<double>(sum.points)); };
            result.push_back({TextureName(texture.header), average(sum.red), average(sum.green), average(sum.blue),
                              average(sum.opacity) / 255.0f});
        });
        return result;
    }

    std::vector<OpacityPicture> ReadOpacity(Bytes data)
    {
        std::vector<OpacityPicture> result;
        ForEachTexture(data, ~0u, [&](const Texture& texture)
        {
            OpacityPicture picture{TextureName(texture.header), texture.width, texture.height, {}};
            std::vector<std::uint8_t> values(static_cast<std::size_t>(texture.width) * texture.height, 255);
            ByteReader reader(texture.level);
            if (texture.format == 0)
            {
                for (std::uint8_t& value : values)
                {
                    value = static_cast<std::uint8_t>(reader.Read<std::uint32_t>() >> 24);
                }
            }
            else
            {
                for (std::uint32_t top = 0; top < texture.height; top += 4)
                {
                    for (std::uint32_t left = 0; left < texture.width; left += 4)
                    {
                        std::array<std::uint8_t, 16> block{};
                        if (texture.format == kDxt1)
                        {
                            const auto first = reader.Read<std::uint16_t>();
                            const auto second = reader.Read<std::uint16_t>();
                            const auto choices = reader.Read<std::uint32_t>();
                            for (int i = 0; i < 16; ++i)
                            {
                                block[i] = first <= second && ((choices >> (2 * i)) & 3) == 3 ? 0 : 255;
                            }
                        }
                        else
                        {
                            block = ReadOpacityBlock(reader, texture.format);
                            reader.Skip(8); // the colors
                        }
                        for (std::uint32_t i = 0; i < 16; ++i)
                        {
                            const std::uint32_t x = left + i % 4;
                            const std::uint32_t y = top + i / 4;
                            if (x < texture.width && y < texture.height)
                            {
                                values[static_cast<std::size_t>(y) * texture.width + x] = block[i];
                            }
                        }
                    }
                }
            }
            // A picture that is solid almost everywhere has no pattern.
            constexpr std::uint8_t kSolid = 200;
            if (!values.empty() && std::ranges::min(values) < kSolid)
            {
                picture.values = std::move(values);
            }
            result.push_back(std::move(picture));
        });
        return result;
    }
}
