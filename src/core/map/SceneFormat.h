// The scene file of the 3D map: how its parts follow each other, and the structures in them.
//
//     FileHeader
//     2 grids of heights        gridSide x gridSide floats: the ground, then the obstacles for the camera
//     the light                 PictureHeader, then its levels
//     the tiles                 TileHeader, Part[], Vertex[], 16-bit indices
//     the patterns of bars      their number, then PictureHeader and levels for each
//     the bars                  the number of tiles, then BarHeader, BarPart[], BarVertex[], 16-bit indices for each
//     more parts by name        SURF: GridHeader, 16-bit heights of the ground
//                               ROAD: RoadsHeader, the junctions, Road[], the points of the roads
//
// The baker writes this file on the player's PC, and the map reads it. Nothing here depends on a game.

#pragma once

#include <cstddef>
#include <cstdint>

namespace parallax::map
{
    // A file with another version has to be made again.
    inline constexpr std::uint32_t kSceneVersion = 5;
    inline constexpr char kSceneMagic[4] = {'P', 'M', 'A', 'P'};

    // The light covers a square with this side, in meters, centered on the middle of the map.
    inline constexpr float kLightSide = 6144.0f;

    enum class Layer : std::uint32_t
    {
        Ground,
        Decks, // bridges and upper streets
        Water, // lakes and pools above the sea
        Buildings,
        Sea,
        Cliffs, // steep land, with its light in the colors: see Renderer.cpp
        Tracks, // dirt roads and railways
        Roads,
        HighwayEdges,
        Highways,
        Stripes,  // along the lanes of highways
        Lines,    // between the lanes of streets, and the sleepers of railways
        FarRoads, // wider roads for the view of the whole state
        FarHighways,
        Tunnels, // dashes on the land above them
        Count,
    };
    inline constexpr std::size_t kLayerCount = static_cast<std::size_t>(Layer::Count);

    // Every place exists three times: with all of its details, simplified for the view from above, and as large
    // shapes for the view of the whole state.
    enum class Detail : std::uint32_t
    {
        Full,
        Simple,
        Far,
        Count,
    };
    inline constexpr std::size_t kDetailCount = static_cast<std::size_t>(Detail::Count);

    struct FileHeader
    {
        char magic[4];
        std::uint32_t version;
        std::uint32_t tileCount;
        std::uint32_t waterColor;
        std::uint32_t gridSide; // cells along one side of a grid
        float gridCell;         // meters
        std::uint64_t source;   // changes with the files that the scene was made from
    };
    static_assert(sizeof(FileHeader) == 32);

    struct PictureHeader
    {
        std::uint32_t format; // always 1: one byte per pixel, a shade of gray
        std::uint32_t size;
        std::uint32_t levels;
    };

    struct Vertex
    {
        float x, y, z;
        std::uint32_t color;
    };

    struct TileHeader
    {
        Detail detail;
        float low[3];
        float high[3];
        std::uint32_t vertexCount;
        std::uint32_t indexCount;
        std::uint32_t partCount;
    };

    // The piece of the buffers that belongs to one layer. A layer with too many corners for 16-bit
    // indices has several parts. The parts of a tile are sorted by layer.
    struct Part
    {
        Layer layer;
        std::uint32_t firstVertex;
        std::uint32_t vertexCount;
        std::uint32_t firstIndex;
        std::uint32_t indexCount;
    };

    // Bridges, pylons and cranes are made of thin bars. The game draws them as flat sheets with holes in the
    // picture, and so does the map: a corner of a sheet knows its place in the pattern of the bars.
    struct BarVertex
    {
        float x, y, z;
        std::uint32_t color;
        float u, v;
    };

    struct BarHeader
    {
        float low[3];
        float high[3];
        std::uint32_t vertexCount;
        std::uint32_t indexCount;
        std::uint32_t partCount;
    };

    struct BarPart
    {
        std::uint32_t pattern;
        std::uint32_t firstVertex;
        std::uint32_t vertexCount;
        std::uint32_t firstIndex;
        std::uint32_t indexCount;
    };

    struct GridHeader
    {
        std::uint32_t side; // cells
        float cell;         // meters
    };
    inline constexpr float kSurfaceStep = 1.0f / 32.0f; // meters for one unit of a height in SURF

    struct RoadsHeader
    {
        std::uint32_t junctionCount;
        std::uint32_t roadCount;
        std::uint32_t pointCount;
    };

    // A road between two junctions.
    struct Road
    {
        std::uint32_t from; // a junction
        std::uint32_t to;
        std::uint32_t firstPoint; // its course, from the first junction to the second
        std::uint32_t pointCount;
        std::uint32_t flags; // see RoadFlag
        float length;        // meters
    };

    enum RoadFlag : std::uint32_t
    {
        kForth = 1, // cars drive from the first junction to the second
        kBack = 2,  // and the other way
        kDrawn = 4, // the map shows it; some paths of the traffic lead through yards and parks
    };
}
