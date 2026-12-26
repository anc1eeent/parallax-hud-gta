#include "games/sa/map/MapTools.h"

#include <format>

#include "core/Input.h"
#include "core/Log.h"
#include "core/render/Canvas.h"
#include "core/render/Color.h"
#include "games/sa/Fonts.h"

namespace parallax::sa::map_tools
{
    namespace
    {
        constexpr float kLogEverySeconds = 2.0f;
        constexpr float kDegrees = 180.0f / 3.14159265f;

        struct State
        {
            bool panel = false;
            int marks = 0;
            // Sums since the last line in the log.
            int frames = 0;
            float seconds = 0.0f;
            float mapSeconds = 0.0f;
            // The averages of the last line.
            float frameMilliseconds = 0.0f;
            float mapMilliseconds = 0.0f;
        };

        constinit State gState;

        void StartCounting()
        {
            gState.frames = 0;
            gState.seconds = 0.0f;
            gState.mapSeconds = 0.0f;
        }
    }

    void Reset()
    {
        StartCounting();
    }

    void HandleInput(const map::View& view)
    {
        if (input::Pressed(VK_F11))
        {
            gState.panel = !gState.panel;
        }
        if (input::Pressed('M'))
        {
            ++gState.marks;
            log::Info("Map mark {}: place {:.1f} {:.1f}, distance {:.1f}, turn {:.4f}, tilt {:.1f}", gState.marks, view.x,
                      view.y, view.distance, view.turn, view.tilt * kDegrees);
        }
    }

    void CountFrame(const map::View& view, const map::Renderer& renderer, float seconds, float mapSeconds)
    {
        ++gState.frames;
        gState.seconds += seconds;
        gState.mapSeconds += mapSeconds;
        if (gState.seconds < kLogEverySeconds)
        {
            return;
        }
        const float frames = static_cast<float>(gState.frames);
        gState.frameMilliseconds = gState.seconds / frames * 1000.0f;
        gState.mapMilliseconds = gState.mapSeconds / frames * 1000.0f;
        const map::Renderer::Stats& stats = renderer.LastStats();
        log::Info("Map speed: {:.0f} FPS, a frame {:.1f} ms, the map {:.2f} ms, video card {:.2f} ms, {} triangles in {} "
                  "draws at {:.0f} m, tilt {:.0f}",
                  1000.0f / gState.frameMilliseconds, gState.frameMilliseconds, gState.mapMilliseconds,
                  renderer.GpuMilliseconds(), stats.triangles, stats.drawCalls, view.distance, view.tilt * kDegrees);
        StartCounting();
    }

    void DrawPanel(render::Painter& painter, const map::View& view, const map::Renderer& renderer)
    {
        if (!gState.panel)
        {
            return;
        }
        constexpr render::Color kWhite = render::colors::kWhite;
        constexpr render::Color kPanel = render::Color::FromHex(0x16201A).WithAlpha(215);
        const render::Rect panel = painter.GetCanvas().Place(render::Anchor::Left, {32.0f, 0.0f}, {760.0f, 88.0f});
        painter.FillRoundedRect(panel, 8.0f, kPanel);
        const float fps = gState.frameMilliseconds > 0.0f ? 1000.0f / gState.frameMilliseconds : 0.0f;
        painter.DrawString({panel.left + 20.0f, panel.top + 18.0f},
                           std::format("{:.0f} FPS   map {:.2f} ms   video card {:.2f} ms   {} thousand triangles", fps,
                                       gState.mapMilliseconds, renderer.GpuMilliseconds(),
                                       renderer.LastStats().triangles / 1000),
                           {fonts::Text(), 22.0f, kWhite, 0.0f});
        painter.DrawString({panel.left + 20.0f, panel.top + 52.0f},
                           std::format("place {:.0f}, {:.0f}   distance {:.0f} m   tilt {:.0f}   marks {}", view.x, view.y,
                                       view.distance, view.tilt * kDegrees, gState.marks),
                           {fonts::Text(), 22.0f, kWhite, 0.0f});
    }
}
