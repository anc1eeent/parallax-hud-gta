#include "core/files/Paths.h"

#include <algorithm>
#include <cstddef>
#include <format>
#include <map>
#include <string>
#include <unordered_map>
#include <utility>

#include "core/Log.h"
#include "core/files/TextTable.h"

namespace parallax::files
{
    namespace
    {
        // The structures of a file with paths, as the game stores them.
        struct Header
        {
            std::uint32_t nodeCount;
            std::uint32_t roadNodeCount; // they come first, the footpaths follow
            std::uint32_t footNodeCount;
            std::uint32_t laneCount;
            std::uint32_t linkCount;
        };

        struct StoredNode
        {
            std::uint32_t unused[2];
            std::int16_t position[3]; // eighths of a meter
            std::int16_t cost;
            std::uint16_t firstLink;
            std::uint16_t square;
            std::uint16_t index;
            std::uint8_t width;
            std::uint8_t group;
            std::uint32_t flags;
        };

        // How the lanes lie between two nodes.
        struct StoredLanes
        {
            std::int16_t position[2];
            std::uint16_t square; // the node that it belongs to
            std::uint16_t index;
            std::int8_t direction[2];
            std::uint8_t flags[4];
        };

        struct StoredLink
        {
            std::uint16_t square;
            std::uint16_t index;
        };

        static_assert(sizeof(StoredNode) == 28 && sizeof(StoredLanes) == 14 && sizeof(StoredLink) == 4);

        constexpr std::uint32_t kLinkCount = 15;
        constexpr std::uint32_t kBoats = 1u << 7;
        constexpr std::uint32_t kHighway = 1u << 13;

        struct Square
        {
            std::vector<StoredNode> nodes;
            std::uint32_t roadNodeCount = 0;
            std::vector<StoredLanes> lanes;
            std::vector<StoredLink> links;
            std::vector<std::uint16_t> laneOfLink;
        };

        Square ReadSquare(Bytes data)
        {
            constexpr std::size_t kUnusedBytes = 768;
            ByteReader reader(data);
            const auto header = reader.Read<Header>();
            Square square;
            square.nodes = reader.ReadMany<StoredNode>(header.nodeCount);
            square.roadNodeCount = std::min(header.roadNodeCount, header.nodeCount);
            square.lanes = reader.ReadMany<StoredLanes>(header.laneCount);
            square.links = reader.ReadMany<StoredLink>(header.linkCount);
            reader.Skip(kUnusedBytes);
            square.laneOfLink = reader.ReadMany<std::uint16_t>(header.linkCount);
            return square;
        }

        Vec3 Position(const StoredNode& node)
        {
            constexpr float kUnit = 1.0f / 8.0f;
            return {node.position[0] * kUnit, node.position[1] * kUnit, node.position[2] * kUnit};
        }

        std::uint32_t Key(std::uint32_t square, std::uint32_t index)
        {
            return square << 16 | index;
        }
    }

    RoadNetwork ReadRoadNetwork(const std::vector<std::vector<std::byte>>& files)
    {
        std::vector<Square> squares(files.size());
        for (std::size_t i = 0; i < files.size(); ++i)
        {
            if (files[i].empty())
            {
                continue;
            }
            try
            {
                squares[i] = ReadSquare(files[i]);
            }
            catch (const FileError& error)
            {
                log::Warning("Map: the roads of square {} are left out: {}", i, error.what());
            }
        }

        RoadNetwork network;
        std::unordered_map<std::uint32_t, std::uint32_t> numbers; // of the nodes for cars
        for (std::uint32_t s = 0; s < squares.size(); ++s)
        {
            const Square& square = squares[s];
            for (std::uint32_t i = 0; i < square.nodes.size(); ++i)
            {
                const StoredNode& node = square.nodes[i];
                if (i >= square.roadNodeCount)
                {
                    network.footpaths.push_back(Position(node));
                }
                else if ((node.flags & kBoats) == 0)
                {
                    numbers[Key(s, i)] = static_cast<std::uint32_t>(network.nodes.size());
                    network.nodes.push_back({Position(node), (node.flags & kHighway) != 0});
                }
            }
        }

        std::map<std::pair<std::uint32_t, std::uint32_t>, RoadLink> links;
        for (std::uint32_t s = 0; s < squares.size(); ++s)
        {
            const Square& square = squares[s];
            for (std::uint32_t i = 0; i < square.roadNodeCount; ++i)
            {
                const auto from = numbers.find(Key(s, i));
                if (from == numbers.end())
                {
                    continue;
                }
                const StoredNode& node = square.nodes[i];
                const std::size_t end = std::min<std::size_t>(node.firstLink + (node.flags & kLinkCount), square.links.size());
                for (std::size_t j = node.firstLink; j < end; ++j)
                {
                    const StoredLink& other = square.links[j];
                    const auto to = numbers.find(Key(other.square, other.index));
                    if (to == numbers.end() || to->second == from->second)
                    {
                        continue;
                    }
                    // Lanes towards the node that they belong to, and away from it. One each way if the game says nothing.
                    int forth = 1;
                    int back = 1;
                    const std::uint32_t laneSquare = square.laneOfLink[j] >> 10;
                    const std::uint32_t lane = square.laneOfLink[j] & 1023;
                    if (laneSquare < squares.size() && lane < squares[laneSquare].lanes.size())
                    {
                        const StoredLanes& lanes = squares[laneSquare].lanes[lane];
                        forth = lanes.flags[1] & 7;
                        back = (lanes.flags[1] >> 3) & 7;
                        if (lanes.square != other.square || lanes.index != other.index)
                        {
                            std::swap(forth, back);
                        }
                    }
                    if (from->second > to->second)
                    {
                        std::swap(forth, back);
                    }
                    const auto key = std::minmax(from->second, to->second);
                    RoadLink& link = links[{key.first, key.second}];
                    link.first = key.first;
                    link.second = key.second;
                    link.lanes = std::max(link.lanes, forth + back);
                    link.twoWay = forth > 0 && back > 0;
                    link.forth = std::max(link.forth, forth);
                    link.back = std::max(link.back, back);
                }
            }
        }
        for (const auto& [key, link] : links)
        {
            network.links.push_back(link);
        }
        return network;
    }

    RoadNetwork ReadRoadNetwork(const Archives& archives)
    {
        std::vector<std::vector<std::byte>> squares(kPathSquares);
        for (int i = 0; i < kPathSquares; ++i)
        {
            const std::string name = std::format("nodes{}.dat", i);
            try
            {
                squares[i] = archives.Read(name);
            }
            catch (const FileError& error)
            {
                log::Warning("Map: some roads are missing. {}", error.what());
            }
        }
        return ReadRoadNetwork(squares);
    }

    std::vector<Vec3> ReadTrack(std::string_view text)
    {
        std::vector<Vec3> points;
        std::vector<std::string_view> fields;
        ForEachLine(text, [&](std::string_view line)
        {
            SplitFields(line, fields);
            if (fields.size() < 3)
            {
                return; // the first line, the number of points
            }
            const Row row(fields);
            points.push_back({row.Number(0), row.Number(1), row.Number(2)});
        });
        return points;
    }

    std::vector<std::vector<Vec3>> ReadTracks(const std::filesystem::path& game)
    {
        std::vector<std::vector<Vec3>> tracks;
        for (const std::string_view name : {"tracks.dat", "tracks2.dat", "tracks3.dat", "tracks4.dat"})
        {
            try
            {
                tracks.push_back(ReadTrack(ReadText(game / "data/paths" / name)));
            }
            catch (const FileError& error)
            {
                log::Warning("Map: a railway is left out. {}", error.what());
                tracks.emplace_back();
            }
        }
        return tracks;
    }

    std::vector<WaterShape> ReadWater(std::string_view text)
    {
        constexpr std::size_t kFieldsPerCorner = 7; // where it is, then how the water flows and how high its waves are
        constexpr int kVisible = 1;
        std::vector<WaterShape> shapes;
        std::vector<std::string_view> fields;
        ForEachLine(text, [&](std::string_view line)
        {
            SplitFields(line, fields);
            const std::size_t corners = fields.size() / kFieldsPerCorner;
            if (corners < 3 || corners > 4)
            {
                return;
            }
            const Row row(fields);
            const bool hasFlags = fields.size() % kFieldsPerCorner != 0;
            if (hasFlags && (row.Integer(fields.size() - 1) & kVisible) == 0)
            {
                return;
            }
            WaterShape shape;
            for (std::size_t i = 0; i < corners; ++i)
            {
                const std::size_t first = i * kFieldsPerCorner;
                shape.corners.push_back({row.Number(first), row.Number(first + 1), row.Number(first + 2)});
            }
            shapes.push_back(std::move(shape));
        });
        return shapes;
    }
}
