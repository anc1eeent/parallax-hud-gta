// Draws the scene of the 3D map over the whole screen.
//
// Direct3D 9 without shaders: colors in the corners of the triangles, and one picture of light over everything
// flat. The map is drawn into its own surface with several samples per pixel, so its edges are smooth whatever
// the game's anti-aliasing is set to, and a map that stands still keeps its last picture. Every state of the
// device is put back afterwards.

#pragma once

#include "core/map/Camera.h"
#include "core/map/Scene.h"

#include <chrono>
#include <cstdint>
#include <optional>

namespace parallax::map
{
    class Renderer
    {
    public:
        // Fills the screen with the map. Call inside the game's 2D pass.
        void Draw(IDirect3DDevice9* device, const Scene& scene, const Camera& camera);

        // Direct3D can't restart while something of the map lives in video memory. Call when the device is
        // lost and when the map closes; the next Draw() makes it all again.
        void ReleaseVideoMemory();

        // What the last picture took.
        struct Stats
        {
            std::uint32_t triangles = 0;
            std::uint32_t drawCalls = 0;
        };
        const Stats& LastStats() const
        {
            return stats_;
        }

        // How long the video card works on the map.
        float GpuMilliseconds() const
        {
            return gpu_.milliseconds;
        }

    private:
        using Clock = std::chrono::steady_clock;

        // Measures the video card. Its answer comes a few frames later, so only one measurement is on its way
        // at a time.
        struct GpuClock
        {
            ComPtr<IDirect3DQuery9> disjoint;
            ComPtr<IDirect3DQuery9> frequency;
            ComPtr<IDirect3DQuery9> begin;
            ComPtr<IDirect3DQuery9> end;
            bool waiting = false;
            bool running = false;
            float milliseconds = 0.0f;

            void Start(IDirect3DDevice9* device);
            void Stop();
        };

        struct SmoothTarget
        {
            ComPtr<IDirect3DSurface9> color;
            ComPtr<IDirect3DSurface9> depth;
            UINT width = 0;
            UINT height = 0;
            int samples = 0;
            // The view that the surface shows. While the camera stands still, one drawing serves many frames.
            std::optional<Matrix> shown;
        };

        bool PrepareSmoothTarget(IDirect3DDevice9* device, const D3DSURFACE_DESC& screen);
        void AdaptSmoothness();
        void DrawSmoothScene(IDirect3DDevice9* device, const Scene& scene, const Camera& camera);
        void DrawScene(IDirect3DDevice9* device, const Scene& scene, const Camera& camera);

        Stats stats_;
        GpuClock gpu_;
        std::optional<SmoothTarget> smooth_;
        bool smoothFailed_ = false;
        int mostSamples_ = 8; // to try; a slow video card gets fewer
        Clock::time_point nextCheck_; // of the video card's speed
        ComPtr<IDirect3DStateBlock9> gameStates_; // every state of the device as the game left it
    };
}
