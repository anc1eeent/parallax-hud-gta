// The icons of the map, after GTA 6's: a dark sign on a colored shape that points at its place.
//
// They all come from one picture, so any number of them takes a single draw call; only the
// pictures of scripts take one each. It is made by
// tools/art/map_icons.py and scaled once for the player's screen, which keeps the icons sharp.

#pragma once

#include <span>

#include "core/render/Color.h"
#include "core/render/Geometry.h"
#include "core/render/Painter.h"

struct RwTexture;

namespace parallax::sa::map_icons
{
    // What a sign lies on.
    enum class Shape
    {
        Square,  // shops and other places
        Octagon, // missions
        Hexagon, // property
        Crest,   // things to do
        // Without a sign, and with their middle on the place instead of a tip.
        SmallSquare, // a place from afar
        Diamond,     // what a mission asks to go to
    };

    // Signs have the numbers of the game's radar sprites (eRadarSprite). These come after them.
    enum Sign
    {
        kNoSign = 0,
        kArrow = 64,
        kBook,
        kCar,
        kChevron,
        kPin,
        kBackChevron,
    };

    // The signs of More Radar Icons come after those of the index: one for each picture of the mod, in the order of
    // Blips.cpp. Their pictures are in tools/art/more_radar_glyphs.png.
    inline constexpr int kMoreRadarSigns = 70;
    inline constexpr int kMoreRadarSignCount = 31;

    // The size of the shapes with a tip, without their outline.
    inline constexpr float kWidth = 28.0f;
    inline constexpr float kHeight = 34.0f;
    // How far the middle of the sign is above the tip.
    inline constexpr float kSignHeight = 21.0f;

    struct Icon
    {
        render::Vec2 place; // of the tip
        Shape shape = Shape::Square;
        render::Color color;
        int sign = kNoSign;
        float size = 1.0f;
        float opacity = 1.0f;
        RwTexture* picture = nullptr; // of a script, in place of the sign
    };

    // Registers the event handlers. Call once, after the game version check.
    void Install();

    // Later icons lie on top of earlier ones. `still` puts them on whole pixels of the screen, where they are
    // sharpest. While the map moves, that would make them tremble.
    void Draw(render::Painter& painter, std::span<const Icon> icons, bool still);

    // Only a sign, in one color. 24 units is its full size.
    void DrawSign(render::Painter& painter, render::Vec2 center, int sign, float size, render::Color color);

    // The picture of a script in the place of a sign, in its own colors.
    void DrawPicture(render::Painter& painter, render::Vec2 center, RwTexture* picture, float size, float opacity);
}
