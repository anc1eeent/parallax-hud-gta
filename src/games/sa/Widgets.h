// UI pieces shared by the mod's screens: key caps, the row of prompts at the bottom right, and
// word-wrapped text. Sizes are in virtual canvas units (see core/render/Canvas.h).

#pragma once

#include <span>
#include <string_view>

#include "core/render/Font.h"
#include "core/render/Geometry.h"
#include "core/render/Painter.h"
#include "games/sa/Localization.h"

namespace parallax::sa::widgets
{
    // Distance from the screen edges.
    inline constexpr float kMargin = 96.0f;

    inline constexpr float kKeyHeight = 40.0f;

    // A prompt such as "BACK [BACKSPACE]". Without a key it is a plain label, such as a question.
    // The label follows the game's language; the key's name stays as printed on the keyboard.
    struct Prompt
    {
        localization::Text label;
        const char* key = nullptr;
    };

    // Width of a key cap with this key's name.
    float KeyWidth(const render::Painter& painter, const char* key);

    // A key cap with its right edge at `right` and its vertical center at `centerY`: a white rounded
    // box with a dark ring and the key's name, as GTA draws them. Returns its width.
    float DrawKey(render::Painter& painter, float right, float centerY, const char* key, float opacity);

    // Prompts in a row, right-aligned at the bottom right: "LABEL [KEY]   LABEL [KEY] ...".
    // Every screen puts its row in this same place.
    void DrawPrompts(render::Painter& painter, std::span<const Prompt> prompts, float opacity);

    // Text broken into lines no wider than `width`, at word boundaries. `topLeft.y` is the top of the
    // capital letters of the first line. Returns where the next line would start.
    float DrawParagraph(render::Painter& painter, render::Vec2 topLeft, float width, std::string_view text,
                        const render::TextStyle& style, float lineHeight);
}
