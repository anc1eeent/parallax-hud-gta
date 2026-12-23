#include "games/sa/PauseBackdrop.h"

#include <plugin.h>

#include <algorithm>
#include <chrono>
#include <memory>
#include <optional>
#include <utility>

#include "core/Log.h"
#include "core/render/Color.h"
#include "core/render/Image.h"
#include "core/render/Pixels.h"
#include "games/sa/FrameCapture.h"

namespace parallax::sa::pause_backdrop
{
    namespace
    {
        using Clock = std::chrono::steady_clock;
        using render::Color;
        using render::Image;

        // A quarter of 1080p. After the blur there is no finer detail left to lose.
        constexpr int kFrameHeight = 270;
        // Blur strength as a part of the picture's height: 18 pixels on a 1080p screen.
        constexpr float kBlurSigma = 18.0f / 1080.0f;
        constexpr float kColorFringes = 0.006f;

        // A dark green of the same family as the panel. It darkens the frame, more so at the edges.
        constexpr Color kShade = Color::FromHex(0x16201A);

        struct State
        {
            bool requested = false;
            std::unique_ptr<Image> soft;    // the frame as taken: small, so it is soft when stretched
            std::unique_ptr<Image> blurred;
        };

        // A function-local static, constructed on first use (see Log.cpp for why).
        State& Current()
        {
            static State state;
            return state;
        }

        void TakeFrame()
        {
            State& state = Current();
            if (!state.requested)
            {
                return;
            }
            state.requested = false;

            const auto started = Clock::now();
            std::optional<render::Pixels> frame = CaptureFrame(kFrameHeight);
            if (!frame)
            {
                return;
            }
            const auto captured = Clock::now();

            render::Pixels blurred = *frame;
            render::Blur(blurred, kBlurSigma * static_cast<float>(blurred.height));
            render::AddColorFringes(blurred, kColorFringes);
            state.soft = Image::FromPixels("pause frame", std::move(*frame));
            state.blurred = Image::FromPixels("blurred pause frame", std::move(blurred));

            const auto milliseconds = [](Clock::duration time)
            { return std::chrono::duration<float, std::milli>(time).count(); };
            log::Info("Pause frame: taken in {:.1f} ms, blurred in {:.1f} ms", milliseconds(captured - started),
                      milliseconds(Clock::now() - captured));
        }

        void DrawShade(render::Painter& painter, float opacity)
        {
            const float width = painter.GetCanvas().Width();
            const float height = painter.GetCanvas().Height();
            const Color clear = kShade.WithAlpha(0);
            painter.FillRect({0.0f, 0.0f, width, height}, kShade.WithAlpha(70).Faded(opacity));
            painter.FillVerticalGradient({0.0f, 0.0f, width, height * 0.35f}, kShade.WithAlpha(90).Faded(opacity), clear);
            painter.FillVerticalGradient({0.0f, height * 0.55f, width, height}, clear,
                                         kShade.WithAlpha(170).Faded(opacity));
            painter.FillHorizontalGradient({width * 0.7f, 0.0f, width, height}, clear,
                                           kShade.WithAlpha(110).Faded(opacity));
        }
    }

    void Install()
    {
        // After the world and its post effects, before the HUD.
        plugin::Events::renderEffectsEvent += [] { TakeFrame(); };
        // The textures belong to RenderWare and must be freed before it shuts down.
        plugin::Events::shutdownRwEvent += [] { Release(); };
    }

    void Request()
    {
        Release();
        Current().requested = true;
    }

    bool IsReady()
    {
        return !Current().requested;
    }

    void Draw(render::Painter& painter, float progress)
    {
        progress = std::clamp(progress, 0.0f, 1.0f);
        const render::Rect screen{0.0f, 0.0f, painter.GetCanvas().Width(), painter.GetCanvas().Height()};
        // The game leaves the last picture on the screen while a menu is open, so the first layer covers it all.
        painter.FillRect(screen, kShade);

        const State& state = Current();
        if (!state.soft || !state.blurred)
        {
            return;
        }
        painter.DrawImage(screen, *state.soft);
        painter.DrawImage(screen, *state.blurred, render::colors::kWhite.Faded(progress));
        DrawShade(painter, progress);
    }

    void Release()
    {
        Current() = {};
    }
}
