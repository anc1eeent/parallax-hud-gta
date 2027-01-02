// Draws the scene of the 3D map over the whole screen.
//
// Direct3D 9 without shaders: colors in the corners of the triangles, and one picture of light over everything
// flat. The map is drawn into its own surface with several samples per pixel, so its edges are smooth whatever
// the game's anti-aliasing is set to. The result is kept, and a map that stands still only shows it again. Every
// state of the device is put back afterwards.

#pragma once

#include "core/map/Camera.h"
#include "core/map/Overlay.h"
#include "core/map/PlainColors.h"
#include "core/map/Scene.h"

#include <chrono>
#include <cstdint>
#include <optional>
#include <vector>

namespace parallax::map
{
    // A part of the screen for the map, in pixels.
    struct Window
    {
        float left = 0.0f;
        float top = 0.0f;
        int width = 0;
        int height = 0;
        float radius = 0.0f; // of its corners
        float opacity = 1.0f;
        float lineScale = 1.0f; // pixels for a unit of a line's width
        float buildings = 1.0f; // how opaque they are: in a small window the roads behind towers have to be seen
        std::optional<PlainColors> plain; // for the simple look instead of the 3D one
    };

    // How things look, depending on where the map is drawn.
    struct Look
    {
        float distance = 0.0f;  // from which the whole screen would show everything as small as it is here
        float lineScale = 1.0f; // pixels for a unit of a line's width
        float buildings = 1.0f; // how opaque they are
        std::optional<PlainColors> plain;
    };

    class Renderer
    {
    public:
        // The name tells the maps apart in the log.
        explicit Renderer(const char* name = "Map") : name_(name)
        {
        }

        // Fills the screen with the map and what the game adds to it. Call inside the game's 2D pass.
        void Draw(IDirect3DDevice9* device, const Scene& scene, const Overlay& overlay, const Camera& camera);

        // The same in a window, while the game goes on around it. Things that would be too small there are left out.
        // Returns false if this video card can't do it.
        bool DrawWindow(IDirect3DDevice9* device, const Scene& scene, const Overlay& overlay, const Camera& camera,
                        const Window& window);

        // Direct3D can't restart while something of the map lives in video memory. Call when the device is
        // lost, when it shuts down and when the map closes; the next Draw() makes it all again.
        void ReleaseVideoMemory();

        // The map is drawn with this many rows of pixels at most and stretched over the screen, which is faster on a
        // slow video card. Zero draws every pixel of the screen.
        void LimitHeight(int pixels);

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

        // How long the video card works on the map when it is drawn again.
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

        // What decides how the picture looks.
        struct Content
        {
            Matrix camera{};
            std::uint32_t linesVersion = 0;
            std::uint32_t coverVersion = 0;
            std::optional<PlainColors> plain;

            bool operator==(const Content&) const = default;
        };

        // The last picture of the map. While nothing changes, one drawing serves many frames.
        struct Picture
        {
            ComPtr<IDirect3DSurface9> color; // with all samples
            ComPtr<IDirect3DSurface9> depth;
            ComPtr<IDirect3DTexture9> result; // with one color per pixel
            UINT width = 0;
            UINT height = 0;
            int samples = 0;
            std::optional<Content> content;
        };

        bool DrawOn(IDirect3DDevice9* device, const Scene& scene, const Overlay& overlay, const Camera& camera,
                    const Window* window);
        bool PreparePicture(IDirect3DDevice9* device, D3DFORMAT format, UINT width, UINT height, bool reduced);
        ComPtr<IDirect3DDevice9> Direct3D() const;
        bool CheckDepth(IDirect3DDevice9* device, const Camera& camera);
        bool DrawPicture(IDirect3DDevice9* device, const Scene& scene, const Overlay& overlay, const Camera& camera,
                         const Window* window);
        void AdaptSmoothness();
        void PrepareCover(IDirect3DDevice9* device, const Scene& scene, const Overlay& overlay);
        void DrawScene(IDirect3DDevice9* device, const Scene& scene, const Overlay& overlay, const Camera& camera,
                       const Look& look);

        const char* name_;
        Stats stats_;
        GpuClock gpu_;
        std::optional<Picture> picture_;
        bool pictureFailed_ = false; // the map is drawn right onto the screen then
        bool depthChecked_ = false;
        bool passesBy_ = false; // the map is drawn past other mods, because they change its depth buffer
        ComPtr<IDirect3DTexture9> cover_;
        std::uint32_t coverVersion_ = 0; // of the texture
        // For every tile: the cover hides it, so its details don't have to be drawn.
        std::vector<bool> buriedTiles_;
        std::vector<bool> buriedBars_;
        int mostSamples_ = 8; // to try; a slow video card gets fewer
        UINT mostRows_ = 0;   // of the picture; zero for as many as the screen has
        Clock::time_point nextCheck_; // of the video card's speed
        Clock::time_point lastDraw_;
        float frameMilliseconds_ = 0.0f; // from one drawing to the next while the map moves, on average
        ComPtr<IDirect3DStateBlock9> gameStates_; // every state of the device as the game left it
    };
}
