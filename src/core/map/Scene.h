// The scene of the 3D map: all of its shapes, as they are in the scene file, in the video card's buffers.
//
// The map consists of square tiles. A tile keeps all layers of its place in one pair of buffers, so the whole map is a
// few hundred tiles instead of thousands of pieces. The colors belong to the corners of the triangles: like the map of
// GTA 6, this one is drawn from shapes, so its borders stay sharp however near the camera is.
//
// Nothing here depends on a game. The file is made from the player's own game files and is never shipped: see
// SceneFormat.h for what is in it.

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
#include "core/map/SceneFormat.h"

namespace parallax::map
{
    using Microsoft::WRL::ComPtr;

    inline constexpr DWORD kVertexFormat = D3DFVF_XYZ | D3DFVF_DIFFUSE;
    inline constexpr DWORD kBarFormat = D3DFVF_XYZ | D3DFVF_DIFFUSE | D3DFVF_TEX1;

    struct Tile
    {
        TileHeader header{};
        std::vector<Part> parts;
        // The parts of layer n are those from firstPart[n] up to firstPart[n + 1].
        std::array<std::uint32_t, kLayerCount + 1> firstPart{};
        ComPtr<IDirect3DVertexBuffer9> vertices;
        ComPtr<IDirect3DIndexBuffer9> indices;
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
