#include "games/sa/hud/HudMeter.h"

// <windows.h> has min and max macros that would break std::min and std::max.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <string>
#include <string_view>

#include "core/Log.h"
#include "core/map/Renderer.h"
#include "core/map/Scene.h"
#include "core/render/Color.h"
#include "games/sa/Fonts.h"
#include "games/sa/hud/HudView.h"
#include "games/sa/hud/Minimap.h"

namespace parallax::sa::hud_meter
{
    namespace
    {
        constexpr float kLogEverySeconds = 5.0f;
        constexpr float kMemoryEverySeconds = 60.0f;
        constexpr float kMegabyte = 1024.0f * 1024.0f;

        // Sums of all frames since the last line.
        struct Sums
        {
            int frames = 0;
            int mapFrames = 0; // with the small map
            float seconds = 0.0f;
            float longest = 0.0f; // frame
            float map = 0.0f;
            float marks = 0.0f;
            float parts = 0.0f;
            float gpu = 0.0f; // milliseconds
            float longestGpu = 0.0f;
        };

        struct State
        {
            bool panel = false;
            Sums sums;
            std::string_view mode;
            float memorySeconds = kMemoryEverySeconds; // since the last line about the memory
            bool sceneLoaded = false;
            std::string speedLine;
            std::string mapLine;
            std::string memoryLine;
        };

        // A function-local static, constructed on first use (see Log.cpp for why).
        State& Current()
        {
            static State state;
            return state;
        }

        const char* NameOf(map::Travel travel)
        {
            switch (travel)
            {
            case map::Travel::Driving:
                return "driving";
            case map::Travel::Flying:
                return "flying";
            default:
                return "on foot";
            }
        }

        // The largest piece of free addresses. A 32-bit game runs out of these first: a large texture that finds no piece
        // of its size ends the game, however much memory is free in small ones.
        std::size_t LargestFreePiece()
        {
            std::size_t largest = 0;
            MEMORY_BASIC_INFORMATION piece{};
            const char* address = nullptr;
            while (VirtualQuery(address, &piece, sizeof(piece)) == sizeof(piece))
            {
                if (piece.State == MEM_FREE)
                {
                    largest = std::max(largest, static_cast<std::size_t>(piece.RegionSize));
                }
                const char* next = static_cast<const char*>(piece.BaseAddress) + piece.RegionSize;
                if (next <= address)
                {
                    break;
                }
                address = next;
            }
            return largest;
        }

        // How much of the map lies around the player: what would be in memory if only the near tiles were loaded.
        float MegabytesWithin(const map::Scene& scene, float x, float y, float meters)
        {
            float bytes = 0.0f;
            for (const map::Tile& tile : scene.tiles)
            {
                const map::TileHeader& header = tile.header;
                const float dx = std::max({header.low[0] - x, x - header.high[0], 0.0f});
                const float dy = std::max({header.low[1] - y, y - header.high[1], 0.0f});
                if (std::hypot(dx, dy) < meters)
                {
                    bytes += static_cast<float>(header.vertexCount * sizeof(map::Vertex) + header.indexCount * sizeof(std::uint16_t));
                }
            }
            return bytes / kMegabyte;
        }

        void MeasureMemory(const hud::Values& values)
        {
            State& state = Current();
            MEMORYSTATUSEX memory{};
            memory.dwLength = sizeof(memory);
            GlobalMemoryStatusEx(&memory);
            const float whole = static_cast<float>(memory.ullTotalVirtual) / kMegabyte;
            const float free = static_cast<float>(memory.ullAvailVirtual) / kMegabyte;
            const float largest = static_cast<float>(LargestFreePiece()) / kMegabyte;
            state.memoryLine = std::format("addresses {:.0f} of {:.0f} MB in use, largest free piece {:.0f} MB",
                                            whole - free, whole, largest);
            std::string tiles;
            if (const map::Scene* scene = minimap::Scene())
            {
                const auto& place = values.player.place;
                constexpr float kEverywhere = 1e6f;
                tiles = std::format("; map tiles: {:.1f} MB within 1 km, {:.1f} MB within 2 km, {:.1f} MB in all",
                                    MegabytesWithin(*scene, place.x, place.y, 1000.0f),
                                    MegabytesWithin(*scene, place.x, place.y, 2000.0f),
                                    MegabytesWithin(*scene, place.x, place.y, kEverywhere));
            }
            log::Info("HUD memory: {}{}", state.memoryLine, tiles);
        }

        void WriteSpeed(const hud::Values& values)
        {
            State& state = Current();
            const Sums& sums = state.sums;
            const auto frames = static_cast<float>(sums.frames);
            const auto mapFrames = static_cast<float>(std::max(sums.mapFrames, 1));
            state.speedLine = std::format("{}, {} {:.0f} km/h: {:.0f} FPS, longest frame {:.1f} ms", state.mode,
                                           NameOf(values.player.travel), values.player.speed * 3.6f, frames / sums.seconds,
                                           sums.longest * 1000.0f);
            const float parts = sums.parts / frames * 1000.0f;
            if (sums.mapFrames == 0)
            {
                state.mapLine = std::format("stock radar, HUD {:.2f} ms", parts);
            }
            else
            {
                const map::Renderer::Stats& stats = minimap::Renderer().LastStats();
                state.mapLine = std::format("small map {:.2f} ms + marks {:.2f} ms, HUD {:.2f} ms, video card {:.2f} ms "
                                             "(at most {:.2f}), {} thousand triangles in {} draws, {:.0f} m",
                                             sums.map / mapFrames * 1000.0f, sums.marks / mapFrames * 1000.0f, parts,
                                             sums.gpu / mapFrames, sums.longestGpu, stats.triangles / 1000, stats.drawCalls,
                                             minimap::CameraDistance());
            }
            log::Info("HUD speed: {}; {}", state.speedLine, state.mapLine);
        }
    }

    void CountFrame(const char* mode, const hud::Values& values, float seconds, float parts)
    {
        State& state = Current();
        const bool loaded = minimap::Scene() != nullptr;
        state.memorySeconds += seconds;
        if (state.memorySeconds >= kMemoryEverySeconds || loaded != state.sceneLoaded)
        {
            state.memorySeconds = 0.0f;
            state.sceneLoaded = loaded;
            MeasureMemory(values);
        }

        // A line is about one mode only.
        Sums& sums = state.sums;
        if (state.mode != mode)
        {
            state.mode = mode;
            sums = {};
        }
        // The first frame after a pause says nothing.
        constexpr float kPause = 1.0f;
        if (seconds > kPause)
        {
            return;
        }
        ++sums.frames;
        sums.seconds += seconds;
        sums.longest = std::max(sums.longest, seconds);
        sums.parts += parts;
        if (minimap::IsShown())
        {
            const float gpu = minimap::Renderer().GpuMilliseconds();
            ++sums.mapFrames;
            sums.map += minimap::LastTimes().map;
            sums.marks += minimap::LastTimes().marks;
            sums.gpu += gpu;
            sums.longestGpu = std::max(sums.longestGpu, gpu);
        }
        if (sums.seconds >= kLogEverySeconds)
        {
            WriteSpeed(values);
            sums = {};
        }
    }

    void TogglePanel()
    {
        Current().panel = !Current().panel;
    }

    void DrawPanel(render::Painter& painter)
    {
        const State& state = Current();
        if (!state.panel)
        {
            return;
        }
        constexpr float kLine = 30.0f;
        const render::Rect panel = painter.GetCanvas().Place(render::Anchor::Bottom, {0.0f, -54.0f}, {1000.0f, 116.0f});
        painter.FillRoundedRect(panel, 8.0f, hud::kGlass.WithAlpha(215));
        float top = panel.top + 20.0f;
        for (const std::string* line : {&state.speedLine, &state.mapLine, &state.memoryLine})
        {
            painter.DrawString({panel.left + 20.0f, top}, *line, {fonts::Text(), 19.0f, render::colors::kWhite, 0.0f});
            top += kLine;
        }
    }
}
