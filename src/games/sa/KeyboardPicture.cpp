#include "games/sa/KeyboardPicture.h"

#include <plugin.h>
#include <RenderWare.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <memory>
#include <string_view>

#include "core/Module.h"
#include "core/render/Image.h"
#include "games/sa/Fonts.h"

namespace parallax::sa::keyboard_picture
{
    namespace
    {
        using key_bindings::Input;
        using render::Color;
        using render::Painter;
        using render::Rect;
        using render::TextStyle;
        using render::Vec2;

        constexpr Color kWhite = render::colors::kWhite;

        // A key nobody uses is as white as the others, only its letter and its side are pale.
        constexpr Color kTop = Color::FromHex(0xFCFDF9);
        constexpr Color kPaleSide = Color::FromHex(0xCBD6C2);
        constexpr Color kPaleLetter = Color::FromHex(0x86997F);
        constexpr Color kLetter = Color::FromHex(0x16201A);
        constexpr Color kOutline = Color::FromHex(0x1F3320);

        // --- The keyboard -----------------------------------------------------------------------------

        // A key: its place and size in units of an ordinary key, and either the game's number for it or, for keys
        // with a character, the scan code Windows knows its place by.
        struct Key
        {
            float x;
            float y;
            float width;
            std::string_view label;
            int code = 0;
            int scan = 0;
            float height = 1.0f;
        };

        constexpr float kFunctionRowGap = 0.3f;
        constexpr float kRow1 = 1.0f + kFunctionRowGap;
        constexpr float kRow2 = kRow1 + 1.0f;
        constexpr float kRow3 = kRow2 + 1.0f;
        constexpr float kRow4 = kRow3 + 1.0f;
        constexpr float kRow5 = kRow4 + 1.0f;
        constexpr float kHeight = kRow5 + 1.0f;
        constexpr float kArrows = 15.3f;  // the block with the arrow keys
        constexpr float kNumbers = 18.6f; // the number pad
        constexpr float kWidth = kNumbers + 4.0f;

        constexpr std::array kKeys{
            Key{0.0f, 0.0f, 1.0f, "ESC", rsESC},
            Key{2.0f, 0.0f, 1.0f, "F1", rsF1},
            Key{3.0f, 0.0f, 1.0f, "F2", rsF2},
            Key{4.0f, 0.0f, 1.0f, "F3", rsF3},
            Key{5.0f, 0.0f, 1.0f, "F4", rsF4},
            Key{6.5f, 0.0f, 1.0f, "F5", rsF5},
            Key{7.5f, 0.0f, 1.0f, "F6", rsF6},
            Key{8.5f, 0.0f, 1.0f, "F7", rsF7},
            Key{9.5f, 0.0f, 1.0f, "F8", rsF8},
            Key{11.0f, 0.0f, 1.0f, "F9", rsF9},
            Key{12.0f, 0.0f, 1.0f, "F10", rsF10},
            Key{13.0f, 0.0f, 1.0f, "F11", rsF11},
            Key{14.0f, 0.0f, 1.0f, "F12", rsF12},
            Key{kArrows, 0.0f, 1.0f, "PRT"},
            Key{kArrows + 1.0f, 0.0f, 1.0f, "SCR", rsSCROLL},
            Key{kArrows + 2.0f, 0.0f, 1.0f, "PSE", rsPAUSE},

            Key{0.0f, kRow1, 1.0f, "`", 0, 0x29},
            Key{1.0f, kRow1, 1.0f, "1", 0, 0x02},
            Key{2.0f, kRow1, 1.0f, "2", 0, 0x03},
            Key{3.0f, kRow1, 1.0f, "3", 0, 0x04},
            Key{4.0f, kRow1, 1.0f, "4", 0, 0x05},
            Key{5.0f, kRow1, 1.0f, "5", 0, 0x06},
            Key{6.0f, kRow1, 1.0f, "6", 0, 0x07},
            Key{7.0f, kRow1, 1.0f, "7", 0, 0x08},
            Key{8.0f, kRow1, 1.0f, "8", 0, 0x09},
            Key{9.0f, kRow1, 1.0f, "9", 0, 0x0A},
            Key{10.0f, kRow1, 1.0f, "0", 0, 0x0B},
            Key{11.0f, kRow1, 1.0f, "-", 0, 0x0C},
            Key{12.0f, kRow1, 1.0f, "=", 0, 0x0D},
            Key{13.0f, kRow1, 2.0f, "BACKSPACE", rsBACKSP},

            Key{0.0f, kRow2, 1.5f, "TAB", rsTAB},
            Key{1.5f, kRow2, 1.0f, "Q", 0, 0x10},
            Key{2.5f, kRow2, 1.0f, "W", 0, 0x11},
            Key{3.5f, kRow2, 1.0f, "E", 0, 0x12},
            Key{4.5f, kRow2, 1.0f, "R", 0, 0x13},
            Key{5.5f, kRow2, 1.0f, "T", 0, 0x14},
            Key{6.5f, kRow2, 1.0f, "Y", 0, 0x15},
            Key{7.5f, kRow2, 1.0f, "U", 0, 0x16},
            Key{8.5f, kRow2, 1.0f, "I", 0, 0x17},
            Key{9.5f, kRow2, 1.0f, "O", 0, 0x18},
            Key{10.5f, kRow2, 1.0f, "P", 0, 0x19},
            Key{11.5f, kRow2, 1.0f, "[", 0, 0x1A},
            Key{12.5f, kRow2, 1.0f, "]", 0, 0x1B},
            Key{13.5f, kRow2, 1.5f, "\\", 0, 0x2B},

            Key{0.0f, kRow3, 1.75f, "CAPS", rsCAPSLK},
            Key{1.75f, kRow3, 1.0f, "A", 0, 0x1E},
            Key{2.75f, kRow3, 1.0f, "S", 0, 0x1F},
            Key{3.75f, kRow3, 1.0f, "D", 0, 0x20},
            Key{4.75f, kRow3, 1.0f, "F", 0, 0x21},
            Key{5.75f, kRow3, 1.0f, "G", 0, 0x22},
            Key{6.75f, kRow3, 1.0f, "H", 0, 0x23},
            Key{7.75f, kRow3, 1.0f, "J", 0, 0x24},
            Key{8.75f, kRow3, 1.0f, "K", 0, 0x25},
            Key{9.75f, kRow3, 1.0f, "L", 0, 0x26},
            Key{10.75f, kRow3, 1.0f, ";", 0, 0x27},
            Key{11.75f, kRow3, 1.0f, "'", 0, 0x28},
            Key{12.75f, kRow3, 2.25f, "ENTER", rsENTER},

            Key{0.0f, kRow4, 2.25f, "SHIFT", rsLSHIFT},
            Key{2.25f, kRow4, 1.0f, "Z", 0, 0x2C},
            Key{3.25f, kRow4, 1.0f, "X", 0, 0x2D},
            Key{4.25f, kRow4, 1.0f, "C", 0, 0x2E},
            Key{5.25f, kRow4, 1.0f, "V", 0, 0x2F},
            Key{6.25f, kRow4, 1.0f, "B", 0, 0x30},
            Key{7.25f, kRow4, 1.0f, "N", 0, 0x31},
            Key{8.25f, kRow4, 1.0f, "M", 0, 0x32},
            Key{9.25f, kRow4, 1.0f, ",", 0, 0x33},
            Key{10.25f, kRow4, 1.0f, ".", 0, 0x34},
            Key{11.25f, kRow4, 1.0f, "/", 0, 0x35},
            Key{12.25f, kRow4, 2.75f, "SHIFT", rsRSHIFT},

            Key{0.0f, kRow5, 1.5f, "CTRL", rsLCTRL},
            Key{1.5f, kRow5, 1.0f, "WIN", rsLWIN},
            Key{2.5f, kRow5, 1.25f, "ALT", rsLALT},
            Key{3.75f, kRow5, 6.25f, "SPACE", rsSPACE},
            Key{10.0f, kRow5, 1.25f, "ALT", rsRALT},
            Key{11.25f, kRow5, 1.0f, "WIN", rsRWIN},
            Key{12.25f, kRow5, 1.25f, "MENU", rsAPPS},
            Key{13.5f, kRow5, 1.5f, "CTRL", rsRCTRL},

            Key{kArrows, kRow1, 1.0f, "INS", rsINS},
            Key{kArrows + 1.0f, kRow1, 1.0f, "HOME", rsHOME},
            Key{kArrows + 2.0f, kRow1, 1.0f, "PGUP", rsPGUP},
            Key{kArrows, kRow2, 1.0f, "DEL", rsDEL},
            Key{kArrows + 1.0f, kRow2, 1.0f, "END", rsEND},
            Key{kArrows + 2.0f, kRow2, 1.0f, "PGDN", rsPGDN},
            Key{kArrows + 1.0f, kRow4, 1.0f, "\u2191", rsUP},
            Key{kArrows, kRow5, 1.0f, "\u2190", rsLEFT},
            Key{kArrows + 1.0f, kRow5, 1.0f, "\u2193", rsDOWN},
            Key{kArrows + 2.0f, kRow5, 1.0f, "\u2192", rsRIGHT},

            Key{kNumbers, kRow1, 1.0f, "NUM", rsNUMLOCK},
            Key{kNumbers + 1.0f, kRow1, 1.0f, "/", rsDIVIDE},
            Key{kNumbers + 2.0f, kRow1, 1.0f, "*", rsTIMES},
            Key{kNumbers + 3.0f, kRow1, 1.0f, "-", rsMINUS},
            Key{kNumbers, kRow2, 1.0f, "7", rsPADHOME},
            Key{kNumbers + 1.0f, kRow2, 1.0f, "8", rsPADUP},
            Key{kNumbers + 2.0f, kRow2, 1.0f, "9", rsPADPGUP},
            Key{.x = kNumbers + 3.0f, .y = kRow2, .width = 1.0f, .label = "+", .code = rsPLUS, .height = 2.0f},
            Key{kNumbers, kRow3, 1.0f, "4", rsPADLEFT},
            Key{kNumbers + 1.0f, kRow3, 1.0f, "5", rsPAD5},
            Key{kNumbers + 2.0f, kRow3, 1.0f, "6", rsPADRIGHT},
            Key{kNumbers, kRow4, 1.0f, "1", rsPADEND},
            Key{kNumbers + 1.0f, kRow4, 1.0f, "2", rsPADDOWN},
            Key{kNumbers + 2.0f, kRow4, 1.0f, "3", rsPADPGDN},
            Key{.x = kNumbers + 3.0f, .y = kRow4, .width = 1.0f, .label = "ENT", .code = rsPADENTER, .height = 2.0f},
            Key{kNumbers, kRow5, 2.0f, "0", rsPADINS},
            Key{kNumbers + 2.0f, kRow5, 1.0f, ".", rsPADDEL},
        };

        // The character the game knows a key by: the same translation as in its own GTATranslateKey, so it
        // follows the player's keyboard layout.
        int CodeOf(const Key& key)
        {
            if (key.scan == 0)
            {
                return key.code;
            }
            const UINT virtualKey = MapVirtualKeyA(static_cast<UINT>(key.scan), MAPVK_VSC_TO_VK);
            const UINT character = MapVirtualKeyA(virtualKey, MAPVK_VK_TO_CHAR);
            return character <= 0xFF ? static_cast<int>(character) : 0;
        }

        // What to print on a key. Characters the fonts don't have, such as Cyrillic letters, give way to the ones
        // of the American keyboard.
        std::string LabelOf(const Key& key, int code)
        {
            if (key.scan != 0 && code > ' ' && code < 0x7F)
            {
                return std::string(1, static_cast<char>(code));
            }
            return std::string(key.label);
        }

        struct KeyColors
        {
            Color top;
            Color side;
            Color letter;
        };

        KeyColors ColorsOf(const std::optional<Mark>& mark)
        {
            if (!mark)
            {
                return {kTop, kPaleSide, kPaleLetter};
            }
            switch (mark->emphasis)
            {
            case Emphasis::Strong:
                return {mark->color, render::Mix(mark->color, kOutline, 0.35f), mark->letter};
            case Emphasis::Faint:
                return {kTop, render::Mix(mark->color, kPaleSide, 0.5f), render::Mix(kLetter, kPaleLetter, 0.5f)};
            case Emphasis::Normal:
                break;
            }
            return {kTop, mark->color, kLetter};
        }

        // --- The mouse --------------------------------------------------------------------------------

        // File names by the game's number of the button, from 1.
        constexpr std::array kButtons{"left", "middle", "right", "wheel-up", "wheel-down", "back", "forward"};

        struct Pictures
        {
            std::unique_ptr<render::Image> mouse;
            std::unique_ptr<render::Image> body;
            std::unique_ptr<render::Image> side;
            std::array<std::unique_ptr<render::Image>, kButtons.size()> buttons;
            std::array<std::unique_ptr<render::Image>, kButtons.size()> sides; // only of the two main buttons
            std::array<std::unique_ptr<render::Image>, kButtons.size()> icons;
        };

        // A function-local static, constructed on first use (see Log.cpp for why).
        Pictures& All()
        {
            static Pictures pictures;
            return pictures;
        }

        const render::Image* IconOf(const Input& input)
        {
            return input.mouse && input.code >= 1 && input.code <= static_cast<int>(kButtons.size())
                       ? All().icons[input.code - 1].get()
                       : nullptr;
        }

        // --- Caps ------------------------------------------------------------------------------------

        // The same proportions as the keys of the prompts (Widgets.cpp).
        TextStyle CapText(float height, Color color)
        {
            return {fonts::HeadingBold(), height * 0.66f, color, 0.02f};
        }

        void DrawCapFace(Painter& painter, const Rect& box, const CapStyle& style, float opacity)
        {
            const float radius = box.Height() * 0.18f;
            const float ring = box.Height() * 0.055f;
            painter.FillRoundedRect(box, radius, style.ring.Faded(opacity));
            painter.FillRoundedRect(box.Inset(ring), radius - ring, style.face.Faded(opacity));
        }
    }

    void Install()
    {
        const auto folder = AssetDirectory() / "ui" / "input";
        All().mouse = render::Image::Load(folder / "mouse.png");
        All().body = render::Image::Load(folder / "mouse-body.png");
        All().side = render::Image::Load(folder / "mouse-side.png");
        for (std::size_t i = 0; i < kButtons.size(); ++i)
        {
            All().buttons[i] = render::Image::Load(folder / (std::string("mouse-") + kButtons[i] + ".png"));
            All().icons[i] = render::Image::Load(folder / (std::string("icon-") + kButtons[i] + ".png"));
        }
        All().sides[rsMOUSELEFTBUTTON - 1] = render::Image::Load(folder / "mouse-left-side.png");
        All().sides[rsMOUSERIGHTBUTTON - 1] = render::Image::Load(folder / "mouse-right-side.png");

        // The textures belong to RenderWare and must be freed before it shuts down.
        plugin::Events::shutdownRwEvent += []
        {
            const auto release = [](const std::unique_ptr<render::Image>& image)
            {
                if (image)
                {
                    image->ReleaseTexture();
                }
            };
            release(All().mouse);
            release(All().body);
            release(All().side);
            std::ranges::for_each(All().buttons, release);
            std::ranges::for_each(All().sides, release);
            std::ranges::for_each(All().icons, release);
        };
    }

    float KeyboardHeight(float width)
    {
        return width / kWidth * kHeight;
    }

    void DrawKeyboard(Painter& painter, Vec2 topLeft, float width, const Marks& marks, float opacity)
    {
        const float unit = width / kWidth;
        const float gap = unit * 0.05f;
        const float radius = unit * 0.14f;
        const float outline = unit * 0.045f;
        for (const Key& key : kKeys)
        {
            const Rect box = Rect::FromSize(topLeft.x + key.x * unit, topLeft.y + key.y * unit, key.width * unit,
                                            key.height * unit)
                                 .Inset(gap);
            const int code = CodeOf(key);
            const std::string label = LabelOf(key, code);
            const bool word = label.size() > 1 && static_cast<unsigned char>(label[0]) < 0x80; // not an arrow
            const float size = unit * (word ? 0.38f : 0.55f);

            const std::optional<Mark> mark = code != 0 ? marks({false, code}) : std::nullopt;
            const KeyColors colors = ColorsOf(mark);
            if (mark && mark->emphasis == Emphasis::Strong)
            {
                painter.FillRoundedRect(box.Inset(-unit * 0.09f), radius + unit * 0.09f, kWhite.Faded(opacity));
            }
            // From the outside in: the outline, the side, which shows only at the bottom, and the top.
            painter.FillRoundedRect(box, radius, kOutline.Faded(opacity));
            painter.FillRoundedRect(box.Inset(outline), radius - outline, colors.side.Faded(opacity));
            Rect top = box.Inset(outline);
            top.bottom -= unit * 0.17f;
            painter.FillRoundedRect(top, radius - outline, colors.top.Faded(opacity));
            painter.DrawStringInRect(top, label, {fonts::HeadingBold(), size, colors.letter.Faded(opacity), 0.02f});
        }
    }

    void DrawMouse(Painter& painter, Vec2 topLeft, float height, const Marks& marks, float opacity)
    {
        const Rect box = Rect::FromSize(topLeft.x, topLeft.y, height * kMouseProportion, height);
        const Pictures& pictures = All();
        const auto draw = [&](const std::unique_ptr<render::Image>& image, Color color)
        {
            if (image)
            {
                painter.DrawImage(box, *image, color.Faded(opacity));
            }
        };
        draw(pictures.body, kTop);
        draw(pictures.side, kPaleSide);
        for (std::size_t i = 0; i < kButtons.size(); ++i)
        {
            const std::optional<Mark> mark = marks({true, static_cast<int>(i) + 1});
            const KeyColors colors = ColorsOf(mark);
            // The two main buttons look like the keys. The others are too small for that: they are only there
            // when they are used, in one color.
            if (pictures.sides[i])
            {
                draw(pictures.buttons[i], colors.top);
                draw(pictures.sides[i], colors.side);
            }
            else if (mark)
            {
                draw(pictures.buttons[i], mark->emphasis == Emphasis::Strong ? mark->color : colors.side);
            }
        }
        draw(pictures.mouse, kOutline);
    }

    std::string KeyName(int code)
    {
        struct Name
        {
            int code;
            std::string_view text;
        };
        // Keys whose print alone would be ambiguous: left or right, letters block or number pad.
        static constexpr std::array kNames{
            Name{rsLSHIFT, "L SHIFT"},    Name{rsRSHIFT, "R SHIFT"},   Name{rsLCTRL, "L CTRL"},
            Name{rsRCTRL, "R CTRL"},      Name{rsLALT, "L ALT"},       Name{rsRALT, "R ALT"},
            Name{rsPGUP, "PG UP"},        Name{rsPGDN, "PG DN"},       Name{rsNUMLOCK, "NUM LOCK"},
            Name{rsDIVIDE, "NUM /"},      Name{rsTIMES, "NUM *"},      Name{rsMINUS, "NUM -"},
            Name{rsPLUS, "NUM +"},        Name{rsPADDEL, "NUM ."},     Name{rsPADENTER, "NUM ENTER"},
            Name{rsPADINS, "NUM 0"},      Name{rsPADEND, "NUM 1"},     Name{rsPADDOWN, "NUM 2"},
            Name{rsPADPGDN, "NUM 3"},     Name{rsPADLEFT, "NUM 4"},    Name{rsPAD5, "NUM 5"},
            Name{rsPADRIGHT, "NUM 6"},    Name{rsPADHOME, "NUM 7"},    Name{rsPADUP, "NUM 8"},
            Name{rsPADPGUP, "NUM 9"},     Name{rsSCROLL, "SCROLL"},    Name{rsPAUSE, "PAUSE"},
        };
        if (const auto name = std::ranges::find(kNames, code, &Name::code); name != kNames.end())
        {
            return std::string(name->text);
        }
        for (const Key& key : kKeys)
        {
            if (CodeOf(key) == code)
            {
                return LabelOf(key, code);
            }
        }
        // A character this keyboard doesn't have, from a scheme made on another one.
        return code > ' ' && code < 0x7F ? std::string(1, static_cast<char>(code)) : "?";
    }

    float TextCapWidth(const Painter& painter, std::string_view text, float height)
    {
        return std::max(height, painter.MeasureString(text, CapText(height, kWhite)) + height * 0.56f);
    }

    void DrawTextCap(Painter& painter, Vec2 topLeft, std::string_view text, float height, const CapStyle& style,
                     float opacity)
    {
        const Rect box = Rect::FromSize(topLeft.x, topLeft.y, TextCapWidth(painter, text, height), height);
        DrawCapFace(painter, box, style, opacity);
        painter.DrawStringInRect(box, text, CapText(height, style.letter.Faded(opacity)));
    }

    float CapWidth(const Painter& painter, const Input& input, float height)
    {
        return input.mouse ? height : TextCapWidth(painter, KeyName(input.code), height);
    }

    void DrawCap(Painter& painter, Vec2 topLeft, const Input& input, float height, const CapStyle& style, float opacity)
    {
        if (!input.mouse)
        {
            DrawTextCap(painter, topLeft, KeyName(input.code), height, style, opacity);
            return;
        }
        const Rect box = Rect::FromSize(topLeft.x, topLeft.y, height, height);
        DrawCapFace(painter, box, style, opacity);
        if (const render::Image* icon = IconOf(input))
        {
            painter.DrawImage(box.Inset(height * 0.1f), *icon, style.letter.Faded(opacity));
        }
    }
}
