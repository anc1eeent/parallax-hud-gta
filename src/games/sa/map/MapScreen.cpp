#include "games/sa/map/MapScreen.h"

// <d3d9.h> brings in <windows.h>, whose min and max macros would break std::min and std::max.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX

#include <plugin.h>
#include <CAudioEngine.h>
#include <CMenuManager.h>
#include <CPad.h>
#include <RenderWare.h>
#include <eAudioEvents.h>
#include <extensions/Screen.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <optional>
#include <system_error>
#include <vector>

#include "core/Input.h"
#include "core/Log.h"
#include "core/Module.h"
#include "core/map/Camera.h"
#include "core/map/Renderer.h"
#include "core/map/Scene.h"
#include "core/render/Canvas.h"
#include "core/render/Color.h"
#include "core/render/Painter.h"
#include "games/sa/Localization.h"
#include "games/sa/Widgets.h"
#include "games/sa/map/GameInfo.h"
#include "games/sa/map/MapIcons.h"
#include "games/sa/map/MapMarks.h"
#include "games/sa/map/MapTools.h"
#include "games/sa/map/MapView.h"
#include "games/sa/map/Projection.h"

namespace parallax::sa::map_screen
{
    namespace
    {
        using Clock = std::chrono::steady_clock;
        using localization::Text;
        using widgets::Prompt;

        // How far the camera is from the player when the map opens.
        constexpr float kOpeningDistance = 1500.0f;
        constexpr float kFadeInSeconds = 0.18f;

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

        // What the map fades in from: the shade of the pause menu.
        constexpr render::Color kShade = render::Color::FromHex(0x16201A);

        // The left button is down.
        struct Press
        {
            int x = 0;
            int y = 0;
            std::optional<map::Vector> held; // the place of the map that the mouse drags
        };

        struct State
        {
            std::optional<map::Scene> scene;
            bool failed = false; // the scene file is there but can't be used
            bool open = false;
            map::Renderer renderer;
            map::CameraMotion motion;
            map::Matrix lastCamera{}; // of the frame before
            MapMarks marks;
            Clock::time_point openedAt;
            Clock::time_point drawnAt;
            float frameSeconds = 0.0f;
            int mouseX = 0;
            int mouseY = 0;
            bool mousePoints = false; // the ring is at the mouse, not in the middle
            std::optional<Press> press;
            bool onWaypoint = false; // the ring is on the pin of the waypoint
            // The player's own Frame Limiter setting while the map keeps the limiter off.
            std::optional<bool> savedLimiter;
        };

        // A function-local static, constructed on first use (see Log.cpp for why).
        State& Current()
        {
            static State state;
            return state;
        }

        IDirect3DDevice9* Device()
        {
            return static_cast<IDirect3DDevice9*>(RwD3D9GetCurrentD3DDevice());
        }

        float SecondsBetween(Clock::time_point from, Clock::time_point to)
        {
            return std::chrono::duration<float>(to - from).count();
        }

        // --- Loading --------------------------------------------------------------------------------

        // Debug builds take the scene that the research scripts have made. Release builds look next to the mod.
        std::filesystem::path SceneFile()
        {
#if defined(PARALLAX_DEV_ASSETS)
            const std::filesystem::path research =
                std::filesystem::path(PARALLAX_DEV_ASSETS).parent_path() / "bin" / "research" / "map-scene.bin";
            if (std::filesystem::exists(research))
            {
                return research;
            }
#endif
            return AssetDirectory() / "map-scene.bin";
        }

        // The speed of the map means nothing without the video card and the resolution.
        void LogVideoCard(IDirect3DDevice9* device)
        {
            map::ComPtr<IDirect3D9> direct3d;
            D3DDEVICE_CREATION_PARAMETERS created{};
            D3DADAPTER_IDENTIFIER9 card{};
            if (SUCCEEDED(device->GetDirect3D(&direct3d)) && SUCCEEDED(device->GetCreationParameters(&created)) &&
                SUCCEEDED(direct3d->GetAdapterIdentifier(created.AdapterOrdinal, 0, &card)))
            {
                log::Info("Map: {} at {}x{}", card.Description, static_cast<int>(SCREEN_WIDTH),
                          static_cast<int>(SCREEN_HEIGHT));
            }
        }

        // The scene is read when the map opens for the first time and stays in memory.
        bool HasScene()
        {
            State& state = Current();
            if (state.scene)
            {
                return true;
            }
            IDirect3DDevice9* device = Device();
            if (state.failed || !device)
            {
                return false;
            }
            const std::filesystem::path file = SceneFile();
            std::error_code error;
            if (!std::filesystem::exists(file, error))
            {
                log::Info("Map: there is no scene file, so the stock map opens");
                return false;
            }
            state.scene = map::LoadScene(device, file);
            state.failed = !state.scene;
            if (state.scene)
            {
                LogVideoCard(device);
            }
            return state.scene.has_value();
        }

        // --- Keys, mouse and gamepad ----------------------------------------------------------------

        float Aspect()
        {
            return SCREEN_WIDTH / SCREEN_HEIGHT;
        }

        // 1, -1 or 0: which of two directions is held down.
        float Direction(bool forward, bool backward)
        {
            return (forward ? 1.0f : 0.0f) - (backward ? 1.0f : 0.0f);
        }

        void PlaySound(eAudioEvents sound)
        {
            AudioEngine.ReportFrontendAudioEvent(sound, 0.0f, 1.0f);
        }

        // Where the ring is: at the mouse, or in the middle of the screen while keys or a gamepad move the map.
        map::ScreenPoint Cursor(const State& state)
        {
            if (!state.mousePoints)
            {
                return {};
            }
            return {static_cast<float>(state.mouseX) / SCREEN_WIDTH * 2.0f - 1.0f,
                    1.0f - static_cast<float>(state.mouseY) / SCREEN_HEIGHT * 2.0f};
        }

        // The place on the map that the ring points at.
        map::Vector PlaceUnderCursor(const State& state)
        {
            const map::Heights& heights = state.scene->heights;
            const map::Camera camera = map::MakeCamera(state.motion.Current(), state.motion.Ground(), Aspect(), heights);
            return map::PickGround(camera, Cursor(state), heights.ground);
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

        // --- What the screen shows ------------------------------------------------------------------

        std::vector<Prompt> Prompts(const State& state)
        {
            static constexpr Text kCenter{"CENTER", "CENTRER", "ZENTRIEREN", "CENTRA", "CENTRAR"};
            static constexpr Text kFlatView{"2D VIEW", "VUE 2D", "2D-ANSICHT", "VISTA 2D", "VISTA 2D"};
            static constexpr Text kSpaceView{"3D VIEW", "VUE 3D", "3D-ANSICHT", "VISTA 3D", "VISTA 3D"};
            static constexpr Text kTurn{"ROTATE", "PIVOTER", "DREHEN", "RUOTA", "GIRAR"};
            static constexpr Text kSet{"SET WAYPOINT", "PLACER UN REPÈRE", "WEGPUNKT SETZEN", "IMPOSTA TAPPA", "FIJAR DESTINO"};
            static constexpr Text kRemove{"REMOVE WAYPOINT", "RETIRER LE REPÈRE", "WEGPUNKT ENTFERNEN", "RIMUOVI TAPPA",
                                          "QUITAR DESTINO"};
            static constexpr Text kBack{"BACK", "RETOUR", "ZURÜCK", "INDIETRO", "ATRÁS"};

            const bool flat = state.motion.IsFlat();
            std::vector<Prompt> prompts;
            if (!game_info::MarksHidden())
            {
                prompts.push_back({kCenter, "C"});
            }
            prompts.push_back({flat ? kSpaceView : kFlatView, "T"});
            if (!flat)
            {
                prompts.push_back({kTurn, "Q / E"});
            }
            if (!game_info::MarksHidden())
            {
                prompts.push_back({state.onWaypoint ? kRemove : kSet, "ENTER"});
            }
            prompts.push_back({kBack, "BACKSPACE"});
            return prompts;
        }

        std::optional<PlayerMark> MarkPlayer(const Projection& projection)
        {
            if (game_info::MarksHidden())
            {
                return std::nullopt;
            }
            const game_info::Player player = game_info::FindPlayer();
            const std::optional<render::Vec2> position = projection.Place(player.x, player.y, player.z);
            // The arrow lies on the ground, so its direction on the screen follows from a second point ahead.
            constexpr float kAhead = 20.0f;
            const std::optional<render::Vec2> ahead =
                projection.Place(player.x - std::sin(player.heading) * kAhead,
                                 player.y + std::cos(player.heading) * kAhead, player.z, 1000.0f);
            if (!position || !ahead)
            {
                return std::nullopt;
            }
            return PlayerMark{*position, std::atan2(ahead->x - position->x, position->y - ahead->y)};
        }

        std::optional<render::Vec2> MarkWaypoint(const State& state, const Projection& projection)
        {
            const std::optional<game_info::Place> place = game_info::Waypoint();
            if (!place || game_info::MarksHidden())
            {
                return std::nullopt;
            }
            return projection.Place(place->x, place->y, state.scene->heights.ground.At(place->x, place->y));
        }

        // What the ring points at.
        std::optional<Card> DescribeTarget(const State& state)
        {
            const std::optional<MapMarks::Target> target = state.marks.Pointed();
            if (!target)
            {
                return std::nullopt;
            }
            const blips::Blip& blip = *target->blip;
            const game_info::Player player = game_info::FindPlayer();
            return Card{blip.name, game_info::PlaceName(blip.x, blip.y, blip.z),
                        game_info::Distance(std::hypot(blip.x - player.x, blip.y - player.y))};
        }

        // --- The frame limiter ----------------------------------------------------------------------

        // With the limiter on, the game stops at 25 or 30 frames per second in its menus too, which is too few for
        // a moving map. The world stands still meanwhile, so more frames can't break anything. The player's
        // setting has to come back before the menu closes, because the game saves its settings then.
        void LiftFrameLimiter(State& state)
        {
            state.savedLimiter = FrontEndMenuManager.m_bPrefsVsync; // the name in plugin-sdk is wrong
            FrontEndMenuManager.m_bPrefsVsync = false;
        }

        void RestoreFrameLimiter(State& state)
        {
            if (state.savedLimiter)
            {
                FrontEndMenuManager.m_bPrefsVsync = *state.savedLimiter;
                state.savedLimiter.reset();
            }
        }
    }

    void Install()
    {
        map_icons::Install();
        plugin::Events::d3dLostEvent += [] { Current().renderer.ReleaseVideoMemory(); };
        plugin::Events::shutdownRwEvent += []
        {
            State& state = Current();
            state.open = false;
            state.renderer.ReleaseVideoMemory();
            state.scene.reset();
        };
    }

    bool Open()
    {
        State& state = Current();
        if (!HasScene())
        {
            return false;
        }
        if (game_info::MarksHidden())
        {
            // The stock map opens in the middle then, because the player's place would tell nothing.
            state.motion.JumpTo(0.0f, 0.0f, map::kFarthest, state.scene->heights);
        }
        else
        {
            const game_info::Player player = game_info::FindPlayer();
            state.motion.JumpTo(player.x, player.y, kOpeningDistance, state.scene->heights);
        }
        state.open = true;
        state.mouseX = std::clamp(FrontEndMenuManager.m_nMouseTempPosX, 0, static_cast<int>(SCREEN_WIDTH));
        state.mouseY = std::clamp(FrontEndMenuManager.m_nMouseTempPosY, 0, static_cast<int>(SCREEN_HEIGHT));
        state.mousePoints = false;
        state.press.reset();
        state.onWaypoint = false;
        state.marks.Read(state.scene->heights.ground);
        state.openedAt = state.drawnAt = Clock::now();
        state.frameSeconds = 0.0f;
        LiftFrameLimiter(state);
        map_tools::Reset();
        input::Consume(); // the key that opened the map must not act on it
        log::Info("Map opened");
        return true;
    }

    void Close()
    {
        State& state = Current();
        if (!state.open)
        {
            return;
        }
        state.open = false;
        RestoreFrameLimiter(state);
        state.renderer.ReleaseVideoMemory();
        log::Info("Map closed");
    }

    bool IsOpen()
    {
        return Current().open;
    }

    void HandleInput()
    {
        State& state = Current();
        if (!state.open)
        {
            return;
        }
        HandleMouse(state);
        HandleKeyboard(state);
        HandleGamepad(state);
#if defined(DEBUG)
        map_tools::HandleInput(state.motion.Current());
#endif
    }

    void Draw()
    {
        State& state = Current();
        IDirect3DDevice9* device = Device();
        if (!state.open || !device)
        {
            return;
        }

        const Clock::time_point now = Clock::now();
        state.frameSeconds = std::clamp(SecondsBetween(state.drawnAt, now), 0.0001f, 0.1f);
        state.drawnAt = now;
        state.motion.Update(state.frameSeconds, state.scene->heights);

        const map::Camera camera = map::MakeCamera(state.motion.Current(), state.motion.Ground(), Aspect(),
                                                   state.scene->heights);
        state.renderer.Draw(device, *state.scene, camera);
        const float mapSeconds = SecondsBetween(now, Clock::now());

        const render::Canvas canvas(SCREEN_WIDTH, SCREEN_HEIGHT);
        render::Painter painter(canvas);
        const Projection projection(camera, canvas);

        const map::ScreenPoint pointed = Cursor(state);
        render::Vec2 cursor{(pointed.x * 0.5f + 0.5f) * canvas.Width(), (0.5f - pointed.y * 0.5f) * canvas.Height()};
        const std::optional<PlayerMark> player = MarkPlayer(projection);
        const std::optional<render::Vec2> waypoint = MarkWaypoint(state, projection);
        state.onWaypoint = waypoint && IsOnWaypoint(cursor, *waypoint);
        const map::Vector place = PlaceUnderCursor(state);
        // The player and the waypoint lie on top of the marks. While the mouse drags the map, it points at nothing.
        const bool covered = state.onWaypoint || (player && IsOnPlayer(cursor, player->position));
        const bool dragged = state.press && state.press->held;
        state.marks.Update(projection, covered || dragged ? std::nullopt : std::optional(cursor), state.frameSeconds);
        const std::optional<Card> card = DescribeTarget(state);
        if (card)
        {
            cursor = state.marks.Pointed()->center; // the ring closes around the icon
        }
        const std::vector<Prompt> prompts = Prompts(state);
        const View view{
            .time = game_info::Time(),
            .money = game_info::Money(),
            .place = game_info::PlaceName(place.x, place.y, place.z),
            .card = card,
            .player = player,
            .waypoint = waypoint,
            .cursor = cursor,
            .prompts = prompts,
        };
        state.marks.Draw(painter, state.lastCamera == camera.combined);
        state.lastCamera = camera.combined;
        map_screen::Draw(painter, view);

        const float fade = 1.0f - SecondsBetween(state.openedAt, now) / kFadeInSeconds;
        painter.FillRect({0.0f, 0.0f, canvas.Width(), canvas.Height()}, kShade.Faded(fade));

#if defined(DEBUG)
        map_tools::CountFrame(state.motion.Current(), state.renderer, state.frameSeconds, mapSeconds);
        map_tools::DrawPanel(painter, state.motion.Current(), state.renderer);
#else
        static_cast<void>(mapSeconds);
#endif
    }
}
