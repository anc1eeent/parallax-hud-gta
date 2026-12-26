// Everything that the map screen keeps while it is open. Its drawing (MapScreen.cpp) and its controls
// (MapControls.cpp) share it.

#pragma once

#include <chrono>
#include <optional>

#include "core/map/Camera.h"
#include "core/map/Renderer.h"
#include "core/map/Scene.h"
#include "games/sa/map/Districts.h"
#include "games/sa/map/Fog.h"
#include "games/sa/map/GameInfo.h"
#include "games/sa/map/MapIndex.h"
#include "games/sa/map/MapMarks.h"
#include "games/sa/map/MapNames.h"
#include "games/sa/map/MapOverlay.h"
#include "games/sa/map/MapRoute.h"

namespace parallax::sa::map_screen
{
    using Clock = std::chrono::steady_clock;

    // How far the camera is from the player when the map opens.
    inline constexpr float kOpeningDistance = 1500.0f;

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
        MapOverlay overlay;
        map::CameraMotion motion;
        map::Matrix lastCamera{}; // of the frame before
        Districts districts;
        Fog fog;
        MapNames names;
        MapMarks marks;
        MapIndex index;
        Clock::time_point openedAt;
        Clock::time_point drawnAt;
        float frameSeconds = 0.0f;
        int mouseX = 0;
        int mouseY = 0;
        bool mousePoints = false; // the ring is at the mouse, not in the middle
        std::optional<Press> press;
        float wheelLeft = 0.0f; // how many notches of the wheel still work at once
        float scrolled = 0.0f; // the part of a row that the wheel has turned in the index
        bool onWaypoint = false; // the ring is on the waypoint
        std::optional<game_info::Place> goal; // of the way: the waypoint when it was found
        Way way;
        // The player's own Frame Limiter setting while the map keeps the limiter off.
        std::optional<bool> savedLimiter;
    };
}
