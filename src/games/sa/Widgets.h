// UI pieces shared by the mod's screens: the game's logo, key caps, the row of prompts at the bottom
// right, questions and word-wrapped text. Sizes are in virtual canvas units (see core/render/Canvas.h).

#pragma once

#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "core/Gamepad.h"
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
    // Lines under titles, and what is chosen among the tabs of the map.
    inline constexpr render::Color kGold = render::Color::FromHex(0xF2C744);

    // A prompt such as "BACK [BACKSPACE]". Without a key it is a plain label.
    // The label follows the game's language; the key's name stays as printed on the keyboard. While the player uses a
    // gamepad, its button is shown instead of the key; some prompts have two of them.
    struct Prompt
    {
        localization::Text label;
        const char* key = nullptr;
        gamepad::Button button = gamepad::Button::None;
        gamepad::Button secondButton = gamepad::Button::None;
    };

    // Width of a key cap with this key's name.
    float KeyWidth(const render::Painter& painter, const char* key);

    // A key cap with its right edge at `right` and its vertical center at `centerY`: a white rounded
    // box with a dark ring and the key's name, as GTA draws them. Returns its width.
    float DrawKey(render::Painter& painter, float right, float centerY, const char* key, float opacity);

    // The key of a prompt, or its buttons while the player uses a gamepad. 0 if it has none.
    float PromptKeyWidth(const render::Painter& painter, const Prompt& prompt);
    float DrawPromptKey(render::Painter& painter, float right, float centerY, const Prompt& prompt, float opacity);

    // Prompts in a row, right-aligned at the bottom right: "LABEL [KEY]   LABEL [KEY] ...".
    // `margin` is the distance from the screen's right and bottom edges.
    void DrawPrompts(render::Painter& painter, std::span<const Prompt> prompts, float opacity, float margin = kMargin);

    // A question that has to be answered before anything else: a dark sheet at the bottom of the screen with the
    // question, what follows from a yes, and the prompts. The screen behind it gets darker.
    void DrawQuestion(render::Painter& painter, const localization::Text& title, std::string_view text,
                      std::span<const Prompt> prompts, float opacity);

    // The answers to such a question.
    std::span<const Prompt> YesOrNo();

    // What follows from leaving the game for another one, or for good.
    inline constexpr localization::Text kProgressLost{
        "Everything since your last save will be lost.",
        "Tout ce qui s'est passé depuis la dernière sauvegarde sera perdu.",
        "Alles seit dem letzten Speichern geht verloren.",
        "Tutto ciò che è successo dall'ultimo salvataggio andrà perso.",
        "Se perderá todo lo ocurrido desde la última vez que guardaste.",
        "Усе після останнього збереження буде втрачено.",
        "Всё после последнего сохранения будет потеряно.",
        "Tudo o que aconteceu desde o último jogo salvo será perdido.",
        "Son kaydınızdan bu yana yapılan her şey kaybolacak.",
    };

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

    // "Game saved", with a check mark on a green disc before it. Over the world the letters get a dark line around
    // them.
    float SavedWidth(const render::Painter& painter);
    void DrawSaved(render::Painter& painter, render::Vec2 topLeft, float opacity, bool overWorld);

    // The style with a smaller size if the text is wider than `width`, down to about half of it. The size goes down in
    // steps, because every size needs letters of its own in video memory.
    render::TextStyle Fitting(const render::Painter& painter, std::string_view text, render::TextStyle style, float width);

    // A line under a title that fades out to the right.
    void DrawUnderline(render::Painter& painter, float left, float right, float y, float opacity);

    // Text broken into lines no wider than `width`, at word boundaries. `topLeft.y` is the top of the
    // capital letters of the first line. Returns where the next line would start.
    float DrawParagraph(render::Painter& painter, render::Vec2 topLeft, float width, std::string_view text,
                        const render::TextStyle& style, float lineHeight);

    // The same lines, without drawing them.
    std::vector<std::string> BreakLines(const render::Painter& painter, float width, std::string_view text,
                                        const render::TextStyle& style);
}
