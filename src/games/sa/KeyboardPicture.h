// A picture of the keyboard and the mouse, with the keys of the game's actions marked on it, and key caps for
// lists of keys.
//
// The keyboard has the American layout of keys; the letters on it follow the player's keyboard, because the
// game stores letters, not places.

#pragma once

#include <functional>
#include <optional>
#include <string>

#include "core/render/Color.h"
#include "core/render/Painter.h"
#include "games/sa/KeyBindings.h"

namespace parallax::sa::keyboard_picture
{
    // Loads the pictures of the mouse. Call once, after the game version check.
    void Install();

    enum class Emphasis
    {
        Normal,
        Faint,  // something else is selected
        Strong, // this one is selected
    };

    // How a key or a mouse button is marked. Every key is white; the mark colors its side, and a selected key
    // whole.
    struct Mark
    {
        render::Color color;
        render::Color letter; // on that color
        Emphasis emphasis = Emphasis::Normal;
    };

    // Tells how to mark an input; nothing for one that isn't used.
    using Marks = std::function<std::optional<Mark>(const key_bindings::Input&)>;

    // The keyboard's height for a width.
    float KeyboardHeight(float width);

    void DrawKeyboard(render::Painter& painter, render::Vec2 topLeft, float width, const Marks& marks, float opacity);

    // The mouse is 0.6 times as wide as it is high.
    inline constexpr float kMouseProportion = 0.6f;
    void DrawMouse(render::Painter& painter, render::Vec2 topLeft, float height, const Marks& marks, float opacity);

    // A key cap for lists: the key's name, or a small mouse with the button marked.
    struct CapStyle
    {
        render::Color face;
        render::Color letter;
        render::Color ring;
    };
    float CapWidth(const render::Painter& painter, const key_bindings::Input& input, float height);
    void DrawCap(render::Painter& painter, render::Vec2 topLeft, const key_bindings::Input& input, float height,
                 const CapStyle& style, float opacity);
    // A cap with any text.
    float TextCapWidth(const render::Painter& painter, std::string_view text, float height);
    void DrawTextCap(render::Painter& painter, render::Vec2 topLeft, std::string_view text, float height,
                     const CapStyle& style, float opacity);

    // The name printed on a key, such as "L SHIFT".
    std::string KeyName(int code);
}
