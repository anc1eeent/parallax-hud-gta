// Pictures for the saves on the Load Game screen: a view of the town each save was made in, at the save's time
// of day and in its weather.
//
// The game takes them itself. The Load Game screen covers the panorama, so behind it the panorama can move to
// the right town; a moment later its picture is ready. The pictures stay in memory until the game closes, so
// the Load Game screen of the pause menu has them too: there the world belongs to the player and can't move.
// Nothing is written to disk.

#pragma once

#include "core/render/Painter.h"
#include "games/sa/StartupLoad.h"

namespace parallax::sa::save_pictures
{
    // Registers the event handlers. Call once, after the game version check.
    void Install();

    // Call every frame with the selected save, while the Load Game screen covers the panorama. Prepares
    // the save's picture if there is none yet.
    void Update(const startup::SaveSlot& save);

    // Forgets a picture that isn't taken yet. Call when the Load Game screen closes.
    void Cancel();

    // Draws the save's picture, `width` wide and in the proportions of the screen, or a dark box while it isn't
    // ready. Returns its height; 0 if there is no picture for this save and none on its way.
    float Draw(render::Painter& painter, render::Vec2 topLeft, float width, const startup::SaveSlot& save,
               float opacity);
}
