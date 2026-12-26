#include "games/sa/map/MapTools.h"

#include <algorithm>
#include <cmath>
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
            FrameTimes seconds;
            // The averages of the last line.
            FrameTimes milliseconds;
        };

        constinit State gState;

        // A movement of the wheel, until it stands still for a moment.
        struct Wheel
        {
            int frames = 0; // in which it moved
            float units = 0.0f;
            float largest = 0.0f; // in one frame
            float notches = 0.0f;
            float seconds = 0.0f;
            float still = 0.0f; // for so many seconds
            float distance = 0.0f; // of the camera at the beginning
        };

        constinit Wheel gWheel;

        void StartCounting()
        {
            gState.frames = 0;
            gState.seconds = {};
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

    void CountWheel(float units, float notches, float distance, float seconds)
    {
        constexpr float kPause = 0.4f;
        if (units != 0.0f)
        {
            if (gWheel.frames == 0)
            {
                gWheel.distance = distance;
            }
            ++gWheel.frames;
            gWheel.units += units;
            gWheel.largest = std::max(gWheel.largest, std::abs(units));
            gWheel.notches += notches;
            gWheel.still = 0.0f;
        }
        if (gWheel.frames == 0)
        {
            return;
        }
        gWheel.seconds += seconds;
        gWheel.still += units == 0.0f ? seconds : 0.0f;
        if (gWheel.still > kPause)
        {
            log::Info("Map wheel: {:.0f} units in {} frames and {:.2f} s, at most {:.0f} in a frame, {:.1f} notches used, "
                      "from {:.0f} to {:.0f} m",
                      gWheel.units, gWheel.frames, gWheel.seconds - gWheel.still, gWheel.largest, gWheel.notches,
                      gWheel.distance, distance);
            gWheel = {};
        }
    }

    void CountFrame(const map::View& view, const map::Renderer& renderer, const FrameTimes& times)
    {
        ++gState.frames;
        gState.seconds.frame += times.frame;
        gState.seconds.scene += times.scene;
        gState.seconds.contents += times.contents;
        if (gState.seconds.frame < kLogEverySeconds)
        {
            return;
        }
        const float toAverage = 1000.0f / static_cast<float>(gState.frames);
        const FrameTimes average{gState.seconds.frame * toAverage, gState.seconds.scene * toAverage,
                                 gState.seconds.contents * toAverage};
        gState.milliseconds = average;
        const map::Renderer::Stats& stats = renderer.LastStats();
        log::Info("Map speed: {:.0f} FPS, a frame {:.1f} ms, the map {:.2f} ms, names and marks {:.2f} ms, video card "
                  "{:.2f} ms, {} triangles in {} draws at {:.0f} m, tilt {:.0f}",
                  1000.0f / average.frame, average.frame, average.scene, average.contents, renderer.GpuMilliseconds(),
                  stats.triangles, stats.drawCalls, view.distance, view.tilt * kDegrees);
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
        const FrameTimes& times = gState.milliseconds;
        painter.DrawString({panel.left + 20.0f, panel.top + 18.0f},
                           std::format("{:.0f} FPS   map {:.2f} + {:.2f} ms   video card {:.2f} ms   {} thousand triangles",
                                       times.frame > 0.0f ? 1000.0f / times.frame : 0.0f, times.scene, times.contents,
                                       renderer.GpuMilliseconds(), renderer.LastStats().triangles / 1000),
                           {fonts::Text(), 22.0f, kWhite, 0.0f});
        painter.DrawString({panel.left + 20.0f, panel.top + 52.0f},
                           std::format("place {:.0f}, {:.0f}   distance {:.0f} m   tilt {:.0f}   marks {}", view.x, view.y,
                                       view.distance, view.tilt * kDegrees, gState.marks),
                           {fonts::Text(), 22.0f, kWhite, 0.0f});
    }
}
