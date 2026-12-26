// UI pieces shared by the mod's screens: the game's logo, key caps, the row of prompts at the bottom
// right, and word-wrapped text. Sizes are in virtual canvas units (see core/render/Canvas.h).

#pragma once

#include <span>
#include <string_view>

#include "core/render/Color.h"
#include "core/render/Font.h"
#include "core/render/Geometry.h"
#include "core/render/Painter.h"
#include "games/sa/Localization.h"

namespace parallax::sa::widgets
{
    // Distance from the screen edges.
    inline constexpr float kMargin = 96.0f;

    inline constexpr float kKeyHeight = 40.0f;

    // Text on the white bar of a selected item.
    inline constexpr render::Color kInk = render::Color::FromHex(0x16201A);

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
    // `margin` is the distance from the screen's right and bottom edges.
    void DrawPrompts(render::Painter& painter, std::span<const Prompt> prompts, float opacity, float margin = kMargin);

    // The white bar behind the selected item of a list: solid on the left, then fading out. `solidPart` is
    // how much of its width is solid, from 0 to 1; dark text fits there.
    void DrawHighlight(render::Painter& painter, const render::Rect& row, float solidPart, float opacity);

    // A thin line that fades out to the right, between the items of a list.
    void DrawLine(render::Painter& painter, float left, float right, float y, float opacity);

    // The game's logo. `height` is the distance from the top of the first line to the bottom of the last.
    // Placeholder: set in the mod's font until the real artwork is there.
    void DrawLogo(render::Painter& painter, render::Vec2 topLeft, float height, float opacity);

    // What the mod does in the background, with a thin bar below: `share` goes from 0 to 1. `bottomLeft` is the corner of
    // the bar.
    void DrawProgress(render::Painter& painter, render::Vec2 bottomLeft, float width, const localization::Text& label,
                      float share, float opacity);

    // Text broken into lines no wider than `width`, at word boundaries. `topLeft.y` is the top of the
    // capital letters of the first line. Returns where the next line would start.
    float DrawParagraph(render::Painter& painter, render::Vec2 topLeft, float width, std::string_view text,
                        const render::TextStyle& style, float lineHeight);
}
