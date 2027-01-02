// The small map in the corner of the screen: the 3D map of the map screen, drawn anew in every frame while the game goes on.
// It turns with the camera of the game, shows the marks of the radar and the way to the waypoint, and tells the next turn.
// Above it are the names of districts and vehicles for a moment. The player can choose between the 3D city and a simple look
// with only land, water and roads.

#pragma once

#include "core/map/Renderer.h"
#include "core/map/Scene.h"
#include "core/render/Canvas.h"
#include "games/sa/hud/HudValues.h"

namespace parallax::sa::minimap
{
    // Registers the event handlers. Call once, after the game version check.
    void Install();

    // Call inside the game's 2D pass, in the place of the radar. `seconds` is the time since the last frame. Returns false
    // if there is no 3D map to show: the stock radar is the better choice then.
    bool Draw(const hud::Values& values, float seconds);

    // Call instead of Draw() in a frame that shows the stock radar or none.
    void Hide();

    // Where the map and the cards above it begin on the canvas, so that other parts of the HUD can stand on them.
    float Top(const render::Canvas& canvas);

    // The names have to come from the stock HUD as long as this is false.
    bool IsShown();

    // What the last frame took, in seconds.
    struct Times
    {
        float map = 0.0f;   // the 3D map itself
        float marks = 0.0f; // everything on it and around it
    };
    const Times& LastTimes();
    const map::Renderer& Renderer();
    // Null as long as it isn't loaded.
    const map::Scene* Scene();
    float CameraDistance();
}
