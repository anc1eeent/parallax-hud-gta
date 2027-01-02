#include "games/sa/hud/Minimap.h"

#include <plugin.h>
#include <CHud.h>
#include <CRadar.h>
#include <RenderWare.h>
#include <extensions/Screen.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "core/Log.h"
#include "core/Presence.h"
#include "core/map/Camera.h"
#include "core/map/Follow.h"
#include "core/map/Guide.h"
#include "core/map/Overlay.h"
#include "core/render/Color.h"
#include "core/render/Geometry.h"
#include "core/render/Painter.h"
#include "games/sa/Fonts.h"
#include "games/sa/GameLoop.h"
#include "games/sa/Localization.h"
#include "games/sa/hud/HudView.h"
#include "games/sa/map/Blips.h"
#include "games/sa/map/Districts.h"
#include "games/sa/map/GameInfo.h"
#include "games/sa/map/MapIcons.h"
#include "games/sa/map/MapRoute.h"
#include "games/sa/map/MapScreen.h"
#include "games/sa/map/MapView.h"

namespace parallax::sa::minimap
{
    namespace
    {
        using Clock = std::chrono::steady_clock;
        using localization::Text;
        using localization::Tr;
        using map::Travel;
        using render::Color;
        using render::Painter;
        using render::Rect;
        using render::TextAlign;
        using render::Vec2;

        constexpr Color kWhite = render::colors::kWhite;

        // Layout in virtual units (1920x1080 reference).
        constexpr float kBottom = 54.0f; // from the bottom of the screen
        constexpr float kWidth = 354.0f;
        constexpr float kHeight = 213.0f;
        constexpr float kRadius = 15.0f;
        constexpr float kBorder = 3.0f;
        constexpr float kCardGap = 9.0f;
        constexpr float kCardRadius = 6.0f;
        constexpr float kNameHeight = 48.0f;
        constexpr float kTurnHeight = 72.0f;

        constexpr float kIconSize = 0.8f;
        constexpr float kPlayerSize = 0.8f;

        // In a small window towers would hide the roads behind them.
        constexpr float kBuildings = 0.74f;

        // The way to the waypoint.
        constexpr float kArrived = 20.0f;   // meters
        constexpr float kOffRoute = 40.0f;  // meters
        constexpr float kOffSeconds = 1.5f; // so long, before a new way is looked for
        constexpr float kSearchEverySeconds = 2.0f;

        constexpr float kNameSeconds = 4.0f;

        struct WayState
        {
            std::optional<game_info::Place> goal;
            map::Guide guide;
            map::Overlay overlay;
            float shownFrom = -1.0f; // what was left of the way when its line was made
            float offSeconds = 0.0f;
            float searchedSeconds = 0.0f; // ago
        };

        struct State
        {
            const map::Scene* scene = nullptr;
            float askedSeconds = 0.0f; // until the scene is asked for again
            bool failed = false;       // this video card can't draw into a window
            map::Renderer renderer{"Minimap"};
            map::FollowMotion motion;
            Districts districts;
            WayState way;
            std::vector<map_icons::Icon> icons;

            Presence name;
            std::string shownName;
            Watched<std::string> zone;
            Watched<std::string> vehicle;
            Presence turn;
            map::Guide::Turn shownTurn;

            float cardsHeight = 0.0f; // above the map
            bool shown = false;
            Times times;
        };

        // A function-local static, constructed on first use (see Log.cpp for why).
        State& Current()
        {
            static State state;
            return state;
        }

        float SecondsBetween(Clock::time_point from, Clock::time_point to)
        {
            return std::chrono::duration<float>(to - from).count();
        }

        Rect AreaOn(const render::Canvas& canvas)
        {
            return canvas.Place(render::Anchor::BottomLeft, {hud::kSideMargin, -kBottom}, {kWidth, kHeight});
        }

        // The file of the scene may still be in the making, so it is asked for again from time to time.
        bool FindScene(State& state, float seconds)
        {
            if (state.scene)
            {
                return true;
            }
            state.askedSeconds -= seconds;
            if (state.askedSeconds > 0.0f)
            {
                return false;
            }
            state.askedSeconds = 1.0f;
            state.scene = map_screen::SharedScene();
            if (state.scene)
            {
                state.districts.Read(state.scene->heights.surface);
                state.motion.Reset();
            }
            return state.scene != nullptr;
        }

        // --- The way --------------------------------------------------------------------------------

        void FindWayAgain(State& state, const map::Vector& player)
        {
            WayState& way = state.way;
            way.offSeconds = 0.0f;
            way.searchedSeconds = 0.0f;
            way.shownFrom = -1.0f;
            if (!way.goal)
            {
                way.guide.Clear();
                return;
            }
            Way found = FindWay(*state.scene, player, way.goal->x, way.goal->y);
            way.guide.Start(std::move(found.points), found.junctions);
        }

        // Aircraft don't follow roads: for them the waypoint is only a pin.
        void FollowWay(State& state, const map::Followed& player, float seconds)
        {
            WayState& way = state.way;
            std::optional<game_info::Place> goal = game_info::Waypoint();
            const bool flying = player.travel == Travel::Flying;
            if (goal && !flying && std::hypot(goal->x - player.place.x, goal->y - player.place.y) < kArrived)
            {
                game_info::RemoveWaypoint();
                goal.reset();
            }
            way.searchedSeconds += seconds;
            if (goal != way.goal)
            {
                way.goal = goal;
                FindWayAgain(state, player.place);
            }
            if (!way.goal || flying)
            {
                way.offSeconds = flying ? kOffSeconds : 0.0f; // look for it again after the landing
                if (!way.overlay.lines.empty())
                {
                    way.overlay.lines.clear();
                    way.shownFrom = -1.0f;
                    ++way.overlay.linesVersion;
                }
                return;
            }

            const float away = way.guide.Follow(player.place);
            way.offSeconds = away > kOffRoute ? way.offSeconds + seconds : 0.0f;
            if (way.offSeconds > kOffSeconds && way.searchedSeconds > kSearchEverySeconds)
            {
                FindWayAgain(state, player.place);
                way.guide.Follow(player.place);
            }
            // The driven part disappears. While the player stands still, the line stays as it is.
            const float left = way.guide.Left();
            if (std::abs(left - way.shownFrom) > 0.5f)
            {
                way.shownFrom = left;
                way.overlay.lines = LinesOf(way.guide.Ahead(state.motion.Current().distance * 4.0f));
                ++way.overlay.linesVersion;
            }
        }

        // --- Marks ----------------------------------------------------------------------------------

        // Where the places of the world are in the window.
        class WindowProjection
        {
        public:
            WindowProjection(const map::Camera& camera, const Rect& area, const map::Vector& player)
                : camera_(camera), area_(area)
            {
                const auto [x, y, z, w] = map::Project(camera, player.x, player.y, player.z);
                player_ = OnCanvas(x / w, y / w);
            }

            Vec2 Player() const
            {
                return player_;
            }

            // Nothing if the place isn't in `box`, unless `distant`: then it is where the way there leaves the box.
            std::optional<Vec2> Place(const map::Vector& place, const Rect& box, bool distant) const
            {
                const auto [x, y, z, w] = map::Project(camera_, place.x, place.y, place.z);
                if (w > 0.0f)
                {
                    const Vec2 point = OnCanvas(x / w, y / w);
                    if (point.x >= box.left && point.x <= box.right && point.y >= box.top && point.y <= box.bottom)
                    {
                        return point;
                    }
                }
                if (!distant)
                {
                    return std::nullopt;
                }
                // The direction from the player. Behind the camera w is below zero, and this is still the right one.
                const float halfWidth = area_.Width() * 0.5f;
                const float halfHeight = area_.Height() * 0.5f;
                const float px = (player_.x - area_.left) / halfWidth - 1.0f;
                const float py = 1.0f - (player_.y - area_.top) / halfHeight;
                const Vec2 way{(x - px * w) * halfWidth, -(y - py * w) * halfHeight};
                const auto reach = [](float from, float direction, float low, float high)
                {
                    constexpr float kNever = 1e9f;
                    return direction > 0.0f ? (high - from) / direction : direction < 0.0f ? (low - from) / direction : kNever;
                };
                const float part = std::max(std::min(reach(player_.x, way.x, box.left, box.right),
                                                     reach(player_.y, way.y, box.top, box.bottom)),
                                            0.0f);
                return Vec2{player_.x + way.x * part, player_.y + way.y * part};
            }

        private:
            Vec2 OnCanvas(float x, float y) const
            {
                return {area_.left + (x * 0.5f + 0.5f) * area_.Width(), area_.top + (0.5f - y * 0.5f) * area_.Height()};
            }

            const map::Camera& camera_;
            Rect area_;
            Vec2 player_;
        };

        void DrawMarks(Painter& painter, State& state, const WindowProjection& projection, const Rect& area)
        {
            // Marks with a tip stand above their place; the others have it in their middle.
            constexpr float kEdge = 7.0f;
            const Rect standing{area.left + kEdge + map_icons::kWidth * kIconSize * 0.5f,
                                area.top + kEdge + map_icons::kHeight * kIconSize,
                                area.right - kEdge - map_icons::kWidth * kIconSize * 0.5f, area.bottom - kEdge};
            const Rect lying = area.Inset(kEdge + 8.0f);

            state.icons.clear();
            const std::vector<blips::Blip> blips = blips::ReadForRadar();
            for (auto blip = blips.rbegin(); blip != blips.rend(); ++blip) // the most important ones on top
            {
                const bool flat = blip->shape == map_icons::Shape::Diamond || blip->shape == map_icons::Shape::SmallSquare;
                constexpr float kNoHeight = -500.0f; // marks of CLEO+ without a height are far below, and lie on the ground
                const float z = blip->z < kNoHeight ? state.scene->heights.surface.At(blip->x, blip->y) : blip->z;
                const map::Vector place{blip->x, blip->y, std::max(z, 0.0f)};
                if (const std::optional<Vec2> point = projection.Place(place, flat ? lying : standing, !blip->nearOnly))
                {
                    state.icons.push_back({.place = *point,
                                           .shape = blip->shape,
                                           .color = blip->color,
                                           .sign = blip->sprite,
                                           .size = kIconSize * blip->size,
                                           .picture = blip->picture});
                }
            }
            map_icons::Draw(painter, state.icons, false);
        }

        void DrawNorth(Painter& painter, const WindowProjection& projection, const Rect& area, const map::Vector& player)
        {
            constexpr float kFar = 100000.0f;
            constexpr float kSize = 19.0f;
            const std::optional<Vec2> point = projection.Place({player.x, player.y + kFar, player.z}, area.Inset(15.0f), true);
            if (point)
            {
                const Rect disk{point->x - 11.0f, point->y - 11.0f, point->x + 11.0f, point->y + 11.0f};
                painter.FillRoundedRect(disk, 11.0f, hud::kGlass.WithAlpha(205));
                painter.DrawStringInRect(disk, "N", {fonts::TextBold(), kSize, kWhite, 0.0f});
            }
        }

        // --- Around the map -------------------------------------------------------------------------

        void DrawShadow(Painter& painter, const Rect& area)
        {
            constexpr int kLayers = 9;
            for (int i = 1; i <= kLayers; ++i)
            {
                const float reach = 2.0f * static_cast<float>(i);
                Rect shadow = area.Inset(-reach);
                shadow.top += 4.0f;
                shadow.bottom += 4.0f;
                painter.FillRoundedRect(shadow, kRadius + reach, render::colors::kBlack.WithAlpha(13));
            }
        }

        // Which way to go, as an arrow: up to a corner and on to the side, or back.
        void DrawTurnArrow(Painter& painter, const Rect& box, float angle)
        {
            constexpr float kPi = 3.14159265f;
            constexpr float kLine = 6.5f;
            const Vec2 middle{(box.left + box.right) * 0.5f, (box.top + box.bottom) * 0.5f};
            const float side = angle > 0.0f ? 1.0f : -1.0f;
            const auto at = [&](float x, float y) { return Vec2{middle.x + x * side, middle.y + y}; };
            const auto bar = [&](Vec2 a, Vec2 b)
            {
                const float length = std::hypot(b.x - a.x, b.y - a.y);
                const Vec2 across{-(b.y - a.y) / length * kLine * 0.5f, (b.x - a.x) / length * kLine * 0.5f};
                painter.FillPolygon(std::array{Vec2{a.x + across.x, a.y + across.y}, Vec2{b.x + across.x, b.y + across.y},
                                               Vec2{b.x - across.x, b.y - across.y}, Vec2{a.x - across.x, a.y - across.y}},
                                    kWhite);
            };
            const auto head = [&](Vec2 tip, float x, float y) // that looks to (x, y)
            {
                constexpr float kLong = 15.0f;
                constexpr float kWide = 11.0f;
                const Vec2 back{tip.x - x * kLong, tip.y - y * kLong};
                painter.FillPolygon(std::array{tip, Vec2{back.x - y * kWide, back.y + x * kWide},
                                               Vec2{back.x + y * kWide, back.y - x * kWide}},
                                    kWhite);
            };
            const float size = std::abs(angle);
            if (size > 0.83f * kPi) // back
            {
                bar(at(-9.0f, 19.0f), at(-9.0f, -6.0f));
                painter.StrokeArc(at(0.0f, -6.0f), 9.0f, kLine, kPi, 2.0f * kPi, kWhite);
                head(at(9.0f, 16.0f), 0.0f, 1.0f);
                bar(at(9.0f, -7.0f), at(9.0f, 4.0f));
                return;
            }
            // From below to the middle, then into the new direction.
            const Vec2 corner = at(-6.0f, -2.0f);
            const float x = std::sin(size) * side;
            const float y = -std::cos(size);
            const Vec2 tip{corner.x + x * 27.0f, corner.y + y * 24.0f};
            bar({corner.x, middle.y + 20.0f}, {corner.x, corner.y - kLine * 0.3f});
            bar(corner, {tip.x - x * 12.0f, tip.y - y * 12.0f});
            head(tip, x, y);
        }

        void DrawTurnCard(Painter& painter, const Rect& box, const map::Guide::Turn& turn, float opacity)
        {
            static constexpr Text kLeft{"Turn left", "Tournez à gauche", "Links abbiegen", "Svolta a sinistra",
                                        "Gira a la izquierda", "Поверніть ліворуч", "Поверните налево", "Vire à esquerda",
                                        "Sola dön"};
            static constexpr Text kRight{"Turn right", "Tournez à droite", "Rechts abbiegen", "Svolta a destra",
                                         "Gira a la derecha", "Поверніть праворуч", "Поверните направо", "Vire à direita",
                                         "Sağa dön"};
            static constexpr Text kBack{"Make a U-turn", "Faites demi-tour", "Bitte wenden", "Fai inversione", "Da la vuelta",
                                        "Розверніться", "Развернитесь", "Faça o retorno", "U dönüşü yap"};
            constexpr Color kTeal = Color::FromHex(0x14796F);
            constexpr float kBackFrom = 2.6f; // radians

            painter.FillRoundedRect(box, kCardRadius, hud::kGlass.WithAlpha(219).Faded(opacity));
            const Rect arrow{box.left, box.top, box.left + kTurnHeight, box.bottom};
            painter.FillRoundedRect(arrow, kCardRadius, kTeal.Faded(opacity));
            if (opacity > 0.6f)
            {
                DrawTurnArrow(painter, arrow, turn.angle);
            }
            const Text& text = std::abs(turn.angle) > kBackFrom ? kBack : turn.angle > 0.0f ? kRight : kLeft;
            const float left = arrow.right + 15.0f;
            painter.DrawString({left, box.top + 15.0f}, Tr(text), {fonts::TextBold(), 24.0f, kWhite.Faded(opacity), 0.0f});
            // To ten meters, so that the number doesn't flicker.
            painter.DrawString({left, box.top + 43.0f}, game_info::Distance(std::round(turn.distance / 10.0f) * 10.0f),
                               {fonts::TextMedium(), 21.0f, Color::FromHex(0xD9F2B5).Faded(opacity), 0.0f});
        }

        void UpdateCards(State& state, const hud::Values& values, float seconds)
        {
            // The newest name replaces the one before.
            if (state.zone.Changed(values.zone) && !values.zone.empty() && !CHud::bScriptDontDisplayAreaName)
            {
                const std::string name = state.districts.NameAt(values.player.place.x, values.player.place.y);
                state.shownName = name.empty() ? values.zone : name;
                state.name.Show(kNameSeconds);
            }
            if (state.vehicle.Changed(values.vehicle) && !values.vehicle.empty() && !CHud::bScriptDontDisplayVehicleName)
            {
                state.shownName = values.vehicle;
                state.name.Show(kNameSeconds);
            }
            state.name.Update(seconds, false);

            // A turn is told in time to brake.
            const std::optional<map::Guide::Turn> turn =
                state.way.overlay.lines.empty() ? std::nullopt : state.way.guide.NextTurn();
            const bool soon = turn && turn->distance < std::max(90.0f, values.player.speed * 8.0f);
            if (soon)
            {
                state.shownTurn = *turn;
            }
            state.turn.Update(seconds, soon);
        }

        // From the map upwards. Returns how high they are together.
        float DrawCards(Painter& painter, const State& state, const Rect& area)
        {
            float bottom = area.top - kCardGap;
            if (const float opacity = state.name.Opacity(); opacity > 0.0f)
            {
                const Rect box{area.left, bottom - kNameHeight, area.right, bottom};
                painter.FillRoundedRect(box, kCardRadius, hud::kGlass.WithAlpha(219).Faded(opacity));
                painter.DrawStringInRect({box.left + 18.0f, box.top, box.right - 18.0f, box.bottom}, state.shownName,
                                         {fonts::TextMedium(), 22.5f, kWhite.Faded(opacity), 0.0f}, TextAlign::Left);
                bottom -= (kNameHeight + kCardGap) * opacity;
            }
            if (const float opacity = state.turn.Opacity(); opacity > 0.0f)
            {
                DrawTurnCard(painter, {area.left, bottom - kTurnHeight, area.right, bottom}, state.shownTurn, opacity);
                bottom -= (kTurnHeight + kCardGap) * opacity;
            }
            return area.top - kCardGap - bottom;
        }
    }

    void Install()
    {
        plugin::Events::d3dLostEvent += [] { Current().renderer.ReleaseVideoMemory(); };
        // The map frees the scene then, so nothing may draw it any more.
        game_loop::BeforeExit("freeing the minimap", []
        {
            State& state = Current();
            state.renderer.ReleaseVideoMemory();
            state.scene = nullptr;
            state.failed = true;
        });
    }

    bool Draw(const hud::Values& values, float seconds)
    {
        State& state = Current();
        state.shown = false;
        auto* device = static_cast<IDirect3DDevice9*>(RwD3D9GetCurrentD3DDevice());
        if (state.failed || !device || !FindScene(state, seconds))
        {
            return false;
        }

        const Clock::time_point begin = Clock::now();
        // The stock radar does both before it draws anything: other parts of the game read the results.
        CRadar::CalculateCachedSinCos();
        CRadar::SetupAirstripBlips();
        map::Followed player = values.player;
        player.turn = -CRadar::m_fRadarOrientation;
        state.motion.Update(player, seconds, state.scene->heights);
        FollowWay(state, player, seconds);
        UpdateCards(state, values, seconds);

        const render::Canvas canvas(SCREEN_WIDTH, SCREEN_HEIGHT);
        const Rect area = AreaOn(canvas);
        const Rect pixels = canvas.ToScreen(area); // whole ones
        {
            render::Painter painter(canvas);
            DrawShadow(painter, area);
        }
        const map::Window window{.left = pixels.left,
                                 .top = pixels.top,
                                 .width = static_cast<int>(pixels.Width()),
                                 .height = static_cast<int>(pixels.Height()),
                                 .radius = canvas.ToScreen(kRadius),
                                 .lineScale = canvas.Scale(),
                                 .buildings = kBuildings};
        const map::Camera camera = state.motion.MakeCamera(pixels.Width() / std::max(pixels.Height(), 1.0f));
        const Clock::time_point mapBegin = Clock::now();
        const bool drawn = state.renderer.DrawWindow(device, *state.scene, state.way.overlay, camera, window);
        const Clock::time_point mapEnd = Clock::now();
        if (!drawn)
        {
            state.failed = true;
            log::Warning("Minimap: this video card can't draw it, so the stock radar is shown");
            return false;
        }

        Painter painter(canvas);
        const map::Vector ground{player.place.x, player.place.y, state.motion.Ground()};
        const WindowProjection projection(camera, area, ground);
        painter.StrokeRoundedRect(area, kRadius, kBorder, kWhite.WithAlpha(191));
        DrawNorth(painter, projection, area, ground);
        DrawMarks(painter, state, projection, area);
        if (state.way.goal)
        {
            const auto [x, y] = *state.way.goal;
            constexpr float kPinSize = 0.8f;
            const Rect box{area.left + 20.0f, area.top + 44.0f, area.right - 20.0f, area.bottom - 9.0f};
            if (const auto point = projection.Place({x, y, state.scene->heights.surface.At(x, y)}, box, true))
            {
                map_screen::DrawWaypoint(painter, *point, kPinSize);
            }
        }
        // As the map lies on the ground, so does the arrow: its direction follows from a second point ahead.
        constexpr float kAhead = 10.0f;
        const Rect everywhere{-1e6f, -1e6f, 1e6f, 1e6f};
        const Vec2 at = projection.Player();
        if (const auto ahead = projection.Place({ground.x - std::sin(values.heading) * kAhead,
                                                 ground.y + std::cos(values.heading) * kAhead, ground.z},
                                                everywhere, false))
        {
            map_screen::DrawPlayer(painter, {at, std::atan2(ahead->x - at.x, at.y - ahead->y)}, kPlayerSize);
        }
        state.cardsHeight = DrawCards(painter, state, area);
        state.shown = true;
        state.times = {.map = SecondsBetween(mapBegin, mapEnd),
                       .marks = SecondsBetween(begin, mapBegin) + SecondsBetween(mapEnd, Clock::now())};
        return true;
    }

    void Hide()
    {
        Current().shown = false;
        Current().cardsHeight = 0.0f;
    }

    float Top(const render::Canvas& canvas)
    {
        return AreaOn(canvas).top - Current().cardsHeight;
    }

    bool IsShown()
    {
        return Current().shown;
    }

    const Times& LastTimes()
    {
        return Current().times;
    }

    const map::Renderer& Renderer()
    {
        return Current().renderer;
    }

    const map::Scene* Scene()
    {
        return Current().scene;
    }

    float CameraDistance()
    {
        return Current().motion.Current().distance;
    }
}
