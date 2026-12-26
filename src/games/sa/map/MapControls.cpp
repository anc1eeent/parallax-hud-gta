#include "games/sa/map/MapControls.h"

// <d3d9.h> brings in <windows.h>, whose min and max macros would break std::min and std::max.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX

#include <plugin.h>
#include <CAudioEngine.h>
#include <CMenuManager.h>
#include <CPad.h>
#include <eAudioEvents.h>
#include <extensions/Screen.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>

#include "core/Input.h"
#include "core/render/Canvas.h"
#include "games/sa/map/GameInfo.h"
#include "games/sa/map/MapState.h"
#include "games/sa/map/MapView.h"

namespace parallax::sa::map_screen
{
    namespace
    {
        // Per second, while a key is held.
        constexpr float kZoomSpeed = 1.6f;
        constexpr float kMoveSpeed = 0.7f; // parts of the camera's distance
        constexpr float kTurnSpeed = 1.4f; // radians
        // One notch of the mouse wheel.
        constexpr float kZoomPerNotch = 0.22f;
        // How far the mouse turns the map, in radians for one unit of the canvas.
        constexpr float kTurnPerUnit = 0.004f;
        // The mouse has to move so far, in units of the canvas, before a press becomes a drag.
        constexpr float kDragThreshold = 6.0f;

        // 1, -1 or 0: which of two directions is held down.
        float Direction(bool forward, bool backward)
        {
            return (forward ? 1.0f : 0.0f) - (backward ? 1.0f : 0.0f);
        }

        void PlaySound(eAudioEvents sound)
        {
            AudioEngine.ReportFrontendAudioEvent(sound, 0.0f, 1.0f);
        }

        void Zoom(State& state, float amount)
        {
            state.motion.Zoom(amount, Cursor(state), Aspect(), state.scene->heights);
        }

        // `right` and `up` go from -1 to 1.
        void Move(State& state, float right, float up)
        {
            const float step = state.motion.Target().distance * kMoveSpeed * state.frameSeconds;
            state.motion.Pan(right * step, up * step);
        }

        void Turn(State& state, float part)
        {
            state.motion.Turn(part * kTurnSpeed * state.frameSeconds);
        }

        void ToggleFlatView(State& state)
        {
            state.motion.SetFlat(!state.motion.IsFlat());
        }

        // Goes to the player, no farther away than when the map opens.
        void CenterOnPlayer(State& state)
        {
            state.mousePoints = false;
            if (!game_info::MarksHidden())
            {
                const game_info::Player player = game_info::FindPlayer();
                state.motion.FlyTo(player.x, player.y, std::min(state.motion.Target().distance, kOpeningDistance));
            }
        }

        // Sets the waypoint at the mark or the place under the ring, or removes the one that the ring is on.
        void ToggleWaypoint(State& state)
        {
            if (game_info::MarksHidden())
            {
                return;
            }
            if (state.onWaypoint)
            {
                game_info::RemoveWaypoint();
                PlaySound(AE_FRONTEND_BACK);
                return;
            }
            game_info::Place place;
            if (const std::optional<MapMarks::Target> target = state.marks.Pointed())
            {
                place = {target->blip->x, target->blip->y};
            }
            else
            {
                const map::Vector ground = PlaceUnderCursor(state);
                const float edge = map::kEdge - 1.0f;
                place = {std::clamp(ground.x, -edge, edge), std::clamp(ground.y, -edge, edge)};
            }
            PlaySound(game_info::SetWaypoint(place) ? AE_FRONTEND_SELECT : AE_FRONTEND_ERROR);
        }

        void HandleKeyboard(State& state)
        {
            constexpr std::array kMoveKeys{static_cast<int>('W'), static_cast<int>('A'), static_cast<int>('S'),
                                           static_cast<int>('D'), VK_UP, VK_LEFT, VK_DOWN, VK_RIGHT};
            if (std::ranges::any_of(kMoveKeys, [](int key) { return input::Pressed(key); }))
            {
                state.mousePoints = false;
            }
            Move(state,
                 Direction(input::IsDown('D') || input::IsDown(VK_RIGHT), input::IsDown('A') || input::IsDown(VK_LEFT)),
                 Direction(input::IsDown('W') || input::IsDown(VK_UP), input::IsDown('S') || input::IsDown(VK_DOWN)));
            Turn(state, Direction(input::IsDown('E'), input::IsDown('Q')));

            const float away =
                Direction(input::IsDown(VK_SUBTRACT) || input::IsDown(VK_OEM_MINUS) || input::IsDown(VK_NEXT),
                          input::IsDown(VK_ADD) || input::IsDown(VK_OEM_PLUS) || input::IsDown(VK_PRIOR));
            Zoom(state, away * kZoomSpeed * state.frameSeconds);

            if (input::Pressed('T'))
            {
                ToggleFlatView(state);
            }
            if (input::Pressed('C'))
            {
                CenterOnPlayer(state);
            }
            if (input::Pressed(VK_RETURN))
            {
                ToggleWaypoint(state);
            }
        }

        // The left button drags the map or, with a click, sets the waypoint. The right one turns the map, the wheel
        // zooms.
        void HandleMouse(State& state)
        {
            // The game window reports the mouse here, in pixels, while a menu is open.
            const int x = std::clamp(FrontEndMenuManager.m_nMouseTempPosX, 0, static_cast<int>(SCREEN_WIDTH));
            const int y = std::clamp(FrontEndMenuManager.m_nMouseTempPosY, 0, static_cast<int>(SCREEN_HEIGHT));
            const int movedX = x - state.mouseX;
            const bool moved = movedX != 0 || y != state.mouseY;
            state.mouseX = x;
            state.mouseY = y;
            const float pixelsPerUnit = render::Canvas(SCREEN_WIDTH, SCREEN_HEIGHT).Scale();

            if (moved || input::Pressed(VK_LBUTTON))
            {
                state.mousePoints = true;
            }
            if (input::Pressed(VK_LBUTTON))
            {
                state.press = Press{x, y, std::nullopt};
            }
            if (state.press)
            {
                Press& press = *state.press;
                const float distance = std::hypot(static_cast<float>(x - press.x), static_cast<float>(y - press.y));
                if (!press.held && distance > kDragThreshold * pixelsPerUnit)
                {
                    press.held = PlaceUnderCursor(state);
                }
                if (press.held)
                {
                    state.motion.Drag(*press.held, Cursor(state), state.frameSeconds, Aspect(), state.scene->heights);
                }
                if (!input::IsDown(VK_LBUTTON))
                {
                    if (press.held)
                    {
                        state.motion.Release();
                    }
                    // Losing the window's focus also ends the press, but it isn't a click. Neither is a click on the
                    // bar, which hides the map.
                    else if (input::Released(VK_LBUTTON) && static_cast<float>(y) > kBarHeight * pixelsPerUnit)
                    {
                        ToggleWaypoint(state);
                    }
                    state.press.reset();
                }
            }

            if (input::IsDown(VK_RBUTTON))
            {
                state.motion.Turn(static_cast<float>(movedX) / pixelsPerUnit * kTurnPerUnit);
            }

            const CMouseControllerState& mouse = CPad::NewMouseControllerState;
            Zoom(state, Direction(mouse.wheelDown != 0, mouse.wheelUp != 0) * kZoomPerNotch);
        }

        // The left stick moves the map, the right one turns and zooms it, and the triggers zoom too. The buttons are
        // the same as in GTA 6: pressing the left stick goes to the player, pressing the right one switches between
        // 2D and 3D, Square sets the waypoint.
        void HandleGamepad(State& state)
        {
            // While a menu is open, the game keeps the keyboard and the mouse out of this state.
            const CPad* pad = CPad::GetPad(0);
            const CControllerState& now = pad->NewState;
            const CControllerState& before = pad->OldState;
            const auto stick = [](short value) { return std::clamp(static_cast<float>(value) / 128.0f, -1.0f, 1.0f); };

            if (now.LeftStickX != 0 || now.LeftStickY != 0)
            {
                state.mousePoints = false;
                Move(state, stick(now.LeftStickX), -stick(now.LeftStickY));
            }
            Turn(state, stick(now.RightStickX));
            const float away = stick(now.RightStickY) + Direction(now.LeftShoulder2 != 0, now.RightShoulder2 != 0);
            Zoom(state, std::clamp(away, -1.0f, 1.0f) * kZoomSpeed * state.frameSeconds);

            if (now.ShockButtonL != 0 && before.ShockButtonL == 0)
            {
                CenterOnPlayer(state);
            }
            if (now.ShockButtonR != 0 && before.ShockButtonR == 0)
            {
                ToggleFlatView(state);
            }
            if (now.ButtonSquare != 0 && before.ButtonSquare == 0)
            {
                ToggleWaypoint(state);
            }
        }
    }

    float Aspect()
    {
        return SCREEN_WIDTH / SCREEN_HEIGHT;
    }

    map::ScreenPoint Cursor(const State& state)
    {
        if (!state.mousePoints)
        {
            return {};
        }
        return {static_cast<float>(state.mouseX) / SCREEN_WIDTH * 2.0f - 1.0f,
                1.0f - static_cast<float>(state.mouseY) / SCREEN_HEIGHT * 2.0f};
    }

    map::Vector PlaceUnderCursor(const State& state)
    {
        const map::Heights& heights = state.scene->heights;
        const map::Camera camera = map::MakeCamera(state.motion.Current(), state.motion.Ground(), Aspect(), heights);
        return map::PickGround(camera, Cursor(state), heights.ground);
    }

    void HandleControls(State& state)
    {
        HandleMouse(state);
        HandleKeyboard(state);
        HandleGamepad(state);
    }
}
