// Collects the triangles of the map and brings them into the form of the scene file: see core/map/SceneFormat.h.

#pragma once

#include <array>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <map>
#include <ostream>
#include <span>
#include <vector>

#include "core/bake/Simplify.h"
#include "core/bake/Workers.h"
#include "core/map/SceneFormat.h"

namespace parallax::bake
{
    // A triangle with a color at each corner: 0xAARRGGBB.
    struct ColoredShape
    {
        Shape corners;
        std::array<std::uint32_t, 3> colors;
    };

    class SceneBuilder
    {
    public:
        // The triangles go into the tiles in which their middles lie.
        void Add(map::Detail detail, map::Layer layer, std::span<const ColoredShape> triangles);

        // Packs all triangles that came since the last time. That takes a third of the memory, so call it after each
        // large group of them.
        void Pack(const Workers& workers);

        std::uint32_t TileCount() const
        {
            return static_cast<std::uint32_t>(tiles_.size());
        }

        void WriteTiles(std::ostream& file) const;

        // The number of triangles in each layer, for the log.
        std::array<std::array<std::size_t, map::kLayerCount>, map::kDetailCount> CountTriangles() const;

    private:
        struct TileKey
        {
            map::Detail detail;
            int y;
            int x;

            auto operator<=>(const TileKey&) const = default;
        };

        struct PieceKey
        {
            TileKey tile;
            map::Layer layer;

            auto operator<=>(const PieceKey&) const = default;
        };

        // One part of a tile, as it will be in the file.
        struct Piece
        {
            map::Layer layer;
            std::vector<map::Vertex> vertices;
            std::vector<std::uint16_t> indices;
        };

        static std::vector<Piece> PackPiece(map::Layer layer, std::span<const ColoredShape> triangles);

        std::map<PieceKey, std::vector<ColoredShape>> waiting_;
        std::map<TileKey, std::vector<Piece>> tiles_;
    };
}
