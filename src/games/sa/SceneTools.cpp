#include "games/sa/SceneTools.h"

#include <plugin.h>
#include <CCamera.h>
#include <CClock.h>
#include <CMenuManager.h>
#include <CWeather.h>
#include <common.h>
#include <extensions/Screen.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstring>
#include <format>
#include <iterator>
#include <string>

#include "core/Log.h"
#include "core/render/Canvas.h"
#include "core/render/Color.h"
#include "core/render/Painter.h"
#include "games/sa/Fonts.h"
#include "games/sa/Panorama.h"
#include "games/sa/Scenes.h"

namespace parallax::sa::scene_tools
{
    namespace
    {
        using Clock = std::chrono::steady_clock;

        // How far ahead of the camera the captured look-at point is placed. Only the direction matters
        // for a still shot; a point at a sensible distance also makes flights between shots smooth.
        constexpr float kLookAtDistance = 100.0f;
        constexpr float kNoteSeconds = 3.0f;

        // A short message at the top of the screen, such as "Shot copied".
        std::string& NoteText()
        {
            static std::string text;
            return text;
        }

        Clock::time_point gNoteShownAt;

        void ShowNote(std::string text)
        {
            log::Info("{}", text);
            NoteText() = std::move(text);
            gNoteShownAt = Clock::now();
        }

        bool CopyToClipboard(const std::string& text)
        {
            if (!OpenClipboard(nullptr))
            {
                return false;
            }
            EmptyClipboard();
            bool copied = false;
            if (HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, text.size() + 1))
            {
                std::memcpy(GlobalLock(memory), text.c_str(), text.size() + 1);
                GlobalUnlock(memory);
                // On success the clipboard owns the memory; otherwise it is ours to free.
                copied = SetClipboardData(CF_TEXT, memory) != nullptr;
                if (!copied)
                {
                    GlobalFree(memory);
                }
            }
            CloseClipboard();
            return copied;
        }

        std::string FormatVector(const CVector& v)
        {
            return std::format("[{:.1f}, {:.1f}, {:.1f}]", v.x, v.y, v.z);
        }

        // F8: the camera's position and the point it looks at, as a shot for scenes.json.
        void CaptureShot()
        {
            const CMatrix& camera = TheCamera.m_mCameraMatrix;
            const CVector position = camera.GetPosition();
            const CVector lookAt = position + camera.GetForward() * kLookAtDistance;

            const std::string shot =
                std::format("{{ \"position\": {}, \"lookAt\": {} }}", FormatVector(position), FormatVector(lookAt));
            const bool copied = CopyToClipboard(shot);

            // The rest of a scene, as a hint for writing it.
            const CVector player = FindPlayerCoors();
            log::Info("Shot: {}", shot);
            log::Info("  \"city\": \"{}\", \"player\": {}, time {:02}:{:02}, weather \"{}\"",
                      scenes::CityName(scenes::CityAt(position)), FormatVector(player), CClock::ms_nGameClockHours,
                      CClock::ms_nGameClockMinutes, scenes::WeatherName(CWeather::NewWeatherType));
            ShowNote(copied ? "Shot copied to the clipboard (details in the log)" : "Shot written to the log");
        }

        // F6: the scenes file again, and the current scene with its changes, at the same time and weather.
        void ReloadScenes()
        {
            if (!scenes::Reload())
            {
                ShowNote("scenes.json has errors: see the log");
                return;
            }
            scenes::Setup setup = panorama::Current();
            const auto& all = scenes::All();
            const auto same = std::ranges::find(all, setup.scene.id, &scenes::Scene::id);
            setup.scene = same != all.end() ? *same : all.front();
            panorama::Show(setup);
            ShowNote(std::format("Reloaded {} scenes; showing {}", all.size(), setup.scene.id));
        }

        // F7: the scene after the current one in the file, at a random time and weather it allows.
        void NextScene()
        {
            const auto& all = scenes::All();
            const auto current = std::ranges::find(all, panorama::Current().scene.id, &scenes::Scene::id);
            const auto next = current == all.end() || std::next(current) == all.end() ? all.begin() : std::next(current);
            const scenes::Setup setup = scenes::Random(*next);
            panorama::Show(setup);
            ShowNote(std::format("Scene {} ({}), {:02}:{:02}, {}", setup.scene.id, scenes::CityName(setup.scene.city),
                                 setup.hour, setup.minute, scenes::WeatherName(setup.weather)));
        }

        bool JustPressed(int key)
        {
            static std::array<bool, 256> wasDown{};
            const bool isDown = (GetAsyncKeyState(key) & 0x8000) != 0;
            const bool pressed = isDown && !wasDown[key];
            wasDown[key] = isDown;
            return pressed;
        }

        void HandleInput()
        {
            const bool reload = JustPressed(VK_F6);
            const bool next = JustPressed(VK_F7);
            const bool capture = JustPressed(VK_F8);
            if (FrontEndMenuManager.m_bMenuActive)
            {
                return;
            }

            if (capture)
            {
                CaptureShot();
            }
            if (panorama::IsActive())
            {
                if (reload)
                {
                    ReloadScenes();
                }
                else if (next)
                {
                    NextScene();
                }
            }
        }

        void DrawNote()
        {
            const float seconds = std::chrono::duration<float>(Clock::now() - gNoteShownAt).count();
            if (NoteText().empty() || seconds > kNoteSeconds)
            {
                return;
            }
            // Fades out over the last half second.
            const float opacity = std::clamp((kNoteSeconds - seconds) / 0.5f, 0.0f, 1.0f);

            const render::Canvas canvas(SCREEN_WIDTH, SCREEN_HEIGHT);
            render::Painter painter(canvas);
            const render::TextStyle style{fonts::TextMedium(), 26.0f, render::colors::kWhite.Faded(opacity), 0.0f};
            const float width = painter.MeasureString(NoteText(), style);
            const render::Rect box =
                canvas.Place(render::Anchor::Top, {0.0f, 40.0f}, {width + 48.0f, 56.0f});
            painter.FillRoundedRect(box, 12.0f, render::colors::kBlack.WithAlpha(170).Faded(opacity));
            painter.DrawStringInRect(box, NoteText(), style);
        }
    }

    void Install()
    {
        plugin::Events::gameProcessEvent += [] { HandleInput(); };
        plugin::Events::drawingEvent += [] { DrawNote(); };
    }
}
