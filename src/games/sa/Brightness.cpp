#include "games/sa/Brightness.h"

#include <plugin.h>
#include <safetyhook.hpp>
#include <CGamma.h>
#include <CMenuManager.h>
#include <RenderWare.h>
#include <extensions/Screen.h>

#include <algorithm>
#include <cstdint>

#include "core/Log.h"
#include "core/render/Canvas.h"
#include "core/render/Painter.h"

namespace parallax::sa::brightness
{
    namespace
    {
        // RwCamera* RsCameraShowRaster(RwCamera*): puts the finished frame on the screen. The game, its
        // menus and its loading screens all end their frames here.
        constexpr std::uintptr_t kShowFrame = 0x619440;
        // void CGamma::SetGamma(float gamma, bool force)
        constexpr std::uintptr_t kSetGamma = 0x747200;

        // How much the colors are scaled at the ends of the slider: 10 % per step.
        constexpr float kDarkest = 0.5f;
        constexpr float kBrightest = 1.5f;

        // Function-local statics, constructed on first use (see Panorama.cpp for why).
        SafetyHookInline& ShowFrameHook()
        {
            static SafetyHookInline hook;
            return hook;
        }

        SafetyHookInline& SetGammaHook()
        {
            static SafetyHookInline hook;
            return hook;
        }

        float Factor()
        {
            const int value = std::clamp(FrontEndMenuManager.m_nPrefsBrightness, kMin, kMax);
            if (value <= kNormal)
            {
                return kDarkest + (1.0f - kDarkest) * static_cast<float>(value - kMin) / (kNormal - kMin);
            }
            return 1.0f + (kBrightest - 1.0f) * static_cast<float>(value - kNormal) / (kMax - kNormal);
        }

        RwCamera* __cdecl ShowFrame(RwCamera* camera)
        {
            const float factor = Factor();
            // The game has already finished drawing with this camera, so drawing is opened once more.
            if (factor != 1.0f && RwCameraBeginUpdate(camera))
            {
                {
                    const render::Canvas canvas(SCREEN_WIDTH, SCREEN_HEIGHT);
                    render::Painter painter(canvas);
                    painter.ScaleColors({0.0f, 0.0f, canvas.Width(), canvas.Height()}, factor);
                }
                RwCameraEndUpdate(camera);
            }
            return ShowFrameHook().ccall<RwCamera*>(camera);
        }

        // The game still asks for a gamma that follows the setting. Where gamma works, the brightness would
        // then change twice, so it always gets the gamma of the default setting.
        void __fastcall SetGamma(CGamma* self, void*, float, char force)
        {
            SetGammaHook().thiscall<void>(self, static_cast<float>(kNormal) / 512.0f, force);
        }
    }

    void Install()
    {
        ShowFrameHook() = safetyhook::create_inline(reinterpret_cast<void*>(kShowFrame),
                                                    reinterpret_cast<void*>(&ShowFrame));
        if (!ShowFrameHook())
        {
            // The game's own gamma is left alone, so the setting still works where gamma does.
            log::Warning("Couldn't hook RsCameraShowRaster: brightness changes only the monitor's gamma");
            return;
        }

        SetGammaHook() = safetyhook::create_inline(reinterpret_cast<void*>(kSetGamma),
                                                   reinterpret_cast<void*>(&SetGamma));
        if (!SetGammaHook())
        {
            log::Warning("Couldn't hook CGamma::SetGamma: brightness may change twice in full screen");
        }
    }
}
