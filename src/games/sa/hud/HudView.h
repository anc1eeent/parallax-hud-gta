// How the HUD looks, after GTA 6's: thin bars at the top left; stars, the ammunition above the weapon and the money at the
// top right. The colors are San Andreas' own: gold, green and turquoise.
//
// Only drawing. What is shown and when is in Hud.cpp.

#pragma once

#include <optional>
#include <string>
#include <vector>

#include "core/render/Painter.h"
#include "games/sa/hud/HudValues.h"

namespace parallax::sa::hud
{
    // Distance from the left and the right edge of the screen.
    inline constexpr float kSideMargin = 28.0f;

    // The dark glass behind bars and texts.
    inline constexpr render::Color kGlass = render::Color::FromHex(0x16201A);

    enum class BarKind
    {
        Health,
        Armor,
        Stamina,
        Breath,
    };

    struct Bar
    {
        BarKind kind = BarKind::Health;
        float share = 0.0f; // from 0 to 1
        float opacity = 0.0f;
        bool alarm = false; // it flashes
    };

    struct View
    {
        std::vector<Bar> bars; // from top to bottom
        std::optional<float> barsBottom; // where they end, if they can't be at the top

        // Everything else is one column at the right edge. What isn't shown leaves its place to the rest.
        int stars = 0;
        bool starsFlash = false; // the player sees them come or go
        float starsOpacity = 0.0f;
        const Values* values = nullptr;
        float weaponOpacity = 0.0f;
        std::string money;
        float moneyOpacity = 0.0f;
        std::string time;
        float timeOpacity = 0.0f;
    };

    void Draw(render::Painter& painter, const View& view);
}
