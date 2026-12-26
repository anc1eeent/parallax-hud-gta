// The scene of the 3D map: all of its shapes, as they are in the scene file, in the video card's buffers.
//
// The file has a header, two grids of heights, a picture of the light on the land, then square tiles. A tile
// keeps all layers of its place in one pair of buffers, so the whole map is a few hundred tiles instead of
// thousands of pieces. The colors belong to the corners of the triangles: like the map of GTA 6, this one is
// drawn from shapes, so its borders stay sharp however near the camera is.
//
// At the end there can be more parts, each with a name of four letters: SURF, the exact heights of the ground, and
// ROAD, the road network.
//
// Nothing here depends on a game. The file is made from the player's own game files and is never shipped.

#pragma once

// <d3d9.h> brings in <windows.h>, whose min and max macros would break std::min and std::max.
#if !defined(WIN32_LEAN_AND_MEAN)
#define WIN32_LEAN_AND_MEAN
#endif
#if !defined(NOMINMAX)
#define NOMINMAX
#endif

#include <d3d9.h>
#include <wrl/client.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <vector>

#include "core/map/HeightGrid.h"
#include "core/map/Roads.h"

namespace parallax::map
{
    using Microsoft::WRL::ComPtr;

    // The light covers a square with this side, in meters, centered on the middle of the map.
    inline constexpr float kLightSide = 6144.0f;

    struct Vertex
    {
        float x, y, z;
        std::uint32_t color;
    };
    inline constexpr DWORD kVertexFormat = D3DFVF_XYZ | D3DFVF_DIFFUSE;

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

    struct Tile
    {
        TileHeader header{};
        std::vector<Part> parts;
        // The parts of layer n are those from firstPart[n] up to firstPart[n + 1].
        std::array<std::uint32_t, kLayerCount + 1> firstPart{};
        ComPtr<IDirect3DVertexBuffer9> vertices;
        ComPtr<IDirect3DIndexBuffer9> indices;
    };

    // Bridges, pylons and cranes are made of thin bars. The game draws them as flat sheets with holes in the
    // picture, and so does the map: a corner of a sheet knows its place in the pattern of the bars.
    struct BarVertex
    {
        float x, y, z;
        std::uint32_t color;
        float u, v;
    };
    inline constexpr DWORD kBarFormat = D3DFVF_XYZ | D3DFVF_DIFFUSE | D3DFVF_TEX1;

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

    struct BarTile
    {
        BarHeader header{};
        std::vector<BarPart> parts;
        ComPtr<IDirect3DVertexBuffer9> vertices;
        ComPtr<IDirect3DIndexBuffer9> indices;
    };

    struct Scene
    {
        std::uint32_t waterColor = 0;
        Heights heights;
        ComPtr<IDirect3DTexture9> light;
        std::vector<Tile> tiles;
        std::vector<ComPtr<IDirect3DTexture9>> patterns; // how solid the bars are at each point
        std::vector<BarTile> bars;
        Roads roads; // may be empty
    };

    // Reads a scene file. Returns nothing, and writes the reason to the log, if it can't be used.
    std::optional<Scene> LoadScene(IDirect3DDevice9* device, const std::filesystem::path& path);
}
