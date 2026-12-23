// The picture behind the pause menu: the last frame of the game, blurred and darkened.
//
// While a menu is open the game stops drawing the world, so the frame has to be taken before the menu
// opens: Request() it, let the game draw one more frame, then open the menu. The frame is taken before
// the HUD is drawn, so no blurred radar or money shows behind the menu.
//
// The picture is kept in memory, and its texture is rebuilt when needed. It survives Alt+Tab and
// resolution changes.

#pragma once

#include "core/render/Painter.h"

namespace parallax::sa::pause_backdrop
{
    // Registers the event handlers. Call once, after the game version check.
    void Install();

    // Takes the next frame the game draws. Any previous picture is dropped.
    void Request();

    // True once the requested frame has been taken, or can't be.
    bool IsReady();

    // Fills the screen. `progress` goes from 0 to 1 while the menu opens: the frame turns from merely soft
    // into fully blurred and darkened. Without a frame it draws a plain dark background.
    void Draw(render::Painter& painter, float progress);

    // Drops the picture. Call when the menu has closed.
    void Release();
}
