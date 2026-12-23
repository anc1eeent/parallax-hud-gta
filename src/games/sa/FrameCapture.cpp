#include "games/sa/FrameCapture.h"

// <d3d9.h> brings in <windows.h>, whose min and max macros would break std::min and std::max.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX

#include <RenderWare.h>

#include <d3d9.h>
#include <wrl/client.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>

#include "core/Log.h"

namespace parallax::sa
{
    namespace
    {
        using Microsoft::WRL::ComPtr;

        bool Succeeded(HRESULT result, const char* step)
        {
            if (SUCCEEDED(result))
            {
                return true;
            }
            log::Warning("Frame capture: {} failed (0x{:08X})", step, static_cast<std::uint32_t>(result));
            return false;
        }
    }

    std::optional<render::Pixels> CaptureFrame(int height)
    {
        auto* device = static_cast<IDirect3DDevice9*>(RwD3D9GetCurrentD3DDevice());
        if (!device)
        {
            log::Warning("Frame capture: no Direct3D device");
            return std::nullopt;
        }

        ComPtr<IDirect3DSurface9> current;
        D3DSURFACE_DESC screen{};
        if (!Succeeded(device->GetRenderTarget(0, &current), "reading the render target") ||
            !Succeeded(current->GetDesc(&screen), "reading the size of the frame"))
        {
            return std::nullopt;
        }

        // Copying to memory needs both sides in the same format; both of these are four bytes per pixel.
        const D3DFORMAT format = screen.Format == D3DFMT_A8R8G8B8 ? D3DFMT_A8R8G8B8 : D3DFMT_X8R8G8B8;
        int currentWidth = static_cast<int>(screen.Width);
        int currentHeight = static_cast<int>(screen.Height);
        const int targetHeight = std::min(height, currentHeight);
        const int targetWidth =
            std::max(1, static_cast<int>(std::lround(static_cast<float>(currentWidth) * targetHeight / currentHeight)));

        // Copies the current picture into a new surface of the given size and makes that one current.
        const auto scaleTo = [&](int width, int newHeight, D3DTEXTUREFILTERTYPE filter)
        {
            ComPtr<IDirect3DSurface9> next;
            if (!Succeeded(device->CreateRenderTarget(width, newHeight, format, D3DMULTISAMPLE_NONE, 0, FALSE, &next,
                                                      nullptr),
                           "creating a surface") ||
                !Succeeded(device->StretchRect(current.Get(), nullptr, next.Get(), nullptr, filter),
                           "scaling the frame"))
            {
                return false;
            }
            current = next;
            currentWidth = width;
            currentHeight = newHeight;
            return true;
        };

        // An anti-aliased frame has several samples per pixel. They have to be merged first, at full size.
        if (screen.MultiSampleType != D3DMULTISAMPLE_NONE && !scaleTo(currentWidth, currentHeight, D3DTEXF_NONE))
        {
            return std::nullopt;
        }
        // Each step at most halves the size: a linear filter reads only four pixels, so a larger step would
        // skip some of them and small bright details would flicker or vanish.
        while (currentHeight > targetHeight * 2)
        {
            if (!scaleTo(currentWidth / 2, currentHeight / 2, D3DTEXF_LINEAR))
            {
                return std::nullopt;
            }
        }
        if (!scaleTo(targetWidth, targetHeight, D3DTEXF_LINEAR))
        {
            return std::nullopt;
        }

        ComPtr<IDirect3DSurface9> memory;
        D3DLOCKED_RECT locked{};
        if (!Succeeded(device->CreateOffscreenPlainSurface(targetWidth, targetHeight, format, D3DPOOL_SYSTEMMEM,
                                                           &memory, nullptr),
                       "creating a surface in memory") ||
            !Succeeded(device->GetRenderTargetData(current.Get(), memory.Get()), "copying the frame to memory") ||
            !Succeeded(memory->LockRect(&locked, nullptr, D3DLOCK_READONLY), "reading the frame"))
        {
            return std::nullopt;
        }

        render::Pixels pixels;
        pixels.width = targetWidth;
        pixels.height = targetHeight;
        pixels.rgba.resize(static_cast<std::size_t>(targetWidth) * targetHeight * 4);
        for (int y = 0; y < targetHeight; ++y)
        {
            const auto* source = static_cast<const std::uint8_t*>(locked.pBits) + static_cast<std::ptrdiff_t>(y) * locked.Pitch;
            std::uint8_t* target = pixels.rgba.data() + static_cast<std::size_t>(y) * targetWidth * 4;
            for (int x = 0; x < targetWidth; ++x)
            {
                // Direct3D 9 stores these pixels as blue, green, red and an unused byte.
                target[x * 4 + 0] = source[x * 4 + 2];
                target[x * 4 + 1] = source[x * 4 + 1];
                target[x * 4 + 2] = source[x * 4 + 0];
                target[x * 4 + 3] = 255;
            }
        }
        memory->UnlockRect();
        return pixels;
    }
}
