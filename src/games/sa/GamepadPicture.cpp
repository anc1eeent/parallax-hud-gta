#include "games/sa/GamepadPicture.h"

#include <plugin.h>

#include <array>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "core/Module.h"
#include "core/render/Color.h"
#include "core/render/Font.h"
#include "core/render/Image.h"
#include "games/sa/ButtonPicture.h"
#include "games/sa/Fonts.h"
#include "games/sa/GameLoop.h"
#include "games/sa/GamepadActions.h"
#include "games/sa/Localization.h"
#include "games/sa/MenuKeys.h"
#include "games/sa/Widgets.h"

namespace parallax::sa::gamepad_picture
{
    namespace
    {
        using gamepad::Button;
        using key_bindings::Block;
        using key_bindings::Situation;
        using localization::Text;
        using localization::Tr;
        using menu_keys::Style;
        using render::Color;
        using render::Painter;
        using render::Rect;
        using render::TextAlign;
        using render::TextStyle;

        constexpr Color kWhite = render::colors::kWhite;

        // Layout in virtual units (1920x1080 reference).
        constexpr float kPictureWidth = 640.0f;
        constexpr float kSideGap = 14.0f; // between the picture and the buttons
        constexpr float kButtonHeight = 42.0f;
        constexpr float kButtonCell = 74.0f; // the buttons are centered in a column this wide
        constexpr float kRowPitch = 60.0f;
        constexpr float kLabelSize = 31.0f;

        constexpr std::array kLeftSide{Button::LT,   Button::LB,    Button::Up,        Button::Down,
                                       Button::Left, Button::Right, Button::LeftStick, Button::LS};
        constexpr std::array kRightSide{Button::RT, Button::RB,         Button::Y,  Button::B,    Button::X,
                                        Button::A,  Button::RightStick, Button::RS, Button::Back, Button::Start};

        struct Pictures
        {
            std::unique_ptr<render::Image> xbox;
            std::unique_ptr<render::Image> playStation;
        };

        // A function-local static, constructed on first use (see Log.cpp for why).
        Pictures& All()
        {
            static Pictures pictures;
            return pictures;
        }

        // What a button does in a situation. Empty if it does nothing.
        std::string LabelOf(const Situation& situation, Button button)
        {
            static constexpr Text kLook{"Look Around", "Regarder", "Umsehen", "Guarda intorno", "Mirar", "Огляд", "Обзор",
                                        "Olhar em volta", "Etrafa Bak"};
            static constexpr Text kPause{"Pause", "Pause", "Pause", "Pausa", "Pausa", "Пауза", "Пауза", "Pausa",
                                         "Duraklat"};
            if (button == Button::Start)
            {
                return std::string(Tr(kPause));
            }
            std::string label;
            for (const Block& block : situation.blocks)
            {
                for (const key_bindings::Line& line : block.lines)
                {
                    if (gamepad_actions::ButtonOf(line.action) != button)
                    {
                        continue;
                    }
                    // A stick has four actions, one for each direction. Together they are what the block is about.
                    if (button == Button::LeftStick)
                    {
                        return std::string(Tr(block.title));
                    }
                    if (button == Button::RightStick)
                    {
                        break; // it looks around, whatever else it does
                    }
                    const std::string_view name = Tr(line.label);
                    if (label.find(name) == std::string::npos)
                    {
                        label += label.empty() ? "" : " / ";
                        label += name;
                    }
                }
            }
            return button == Button::RightStick ? std::string(Tr(kLook)) : label;
        }

        // The buttons of one side with their names, in the middle of the picture's height. `edge` is where the buttons
        // begin, and `room` is how much place there is for a name.
        void DrawSide(Painter& painter, std::span<const Button> buttons, const Situation& situation, bool isLeft, float edge,
                      float centerY, float room, float scale, float opacity)
        {
            struct Entry
            {
                Button button;
                std::string label;
            };
            std::vector<Entry> entries;
            for (const Button button : buttons)
            {
                if (std::string label = LabelOf(situation, button); !label.empty())
                {
                    entries.push_back({button, localization::Capitals(label)});
                }
            }

            const Style style = menu_keys::ButtonStyle();
            const float pitch = kRowPitch * scale;
            const float height = kButtonHeight * scale;
            const float cell = kButtonCell * scale;
            float y = centerY - static_cast<float>(entries.size()) * pitch * 0.5f;
            for (const Entry& entry : entries)
            {
                const float middle = isLeft ? edge - cell * 0.5f : edge + cell * 0.5f;
                const float width = button_picture::Width(painter, entry.button, style, height);
                button_picture::Draw(painter, {middle - width * 0.5f, y + (pitch - height) * 0.5f}, entry.button, style, height,
                                     opacity);

                const TextStyle text = widgets::Fitting(
                    painter, entry.label, {fonts::Heading(), kLabelSize * scale, kWhite.Faded(opacity), 0.026f}, room);
                const float gap = 8.0f * scale;
                const Rect box = isLeft ? Rect{edge - cell - gap - room, y, edge - cell - gap, y + pitch}
                                        : Rect{edge + cell + gap, y, edge + cell + gap + room, y + pitch};
                painter.DrawStringInRect(box, entry.label, text, isLeft ? TextAlign::Right : TextAlign::Left);
                y += pitch;
            }
        }
    }

    void Install()
    {
        const auto folder = AssetDirectory() / "ui" / "input";
        All().xbox = render::Image::Load(folder / "gamepad-xbox.png");
        All().playStation = render::Image::Load(folder / "gamepad-playstation.png");
        // The textures belong to RenderWare and must be freed before it shuts down.
        game_loop::BeforeExit("freeing the picture of the gamepad", []
        {
            for (const render::Image* image : {All().xbox.get(), All().playStation.get()})
            {
                if (image)
                {
                    image->ReleaseTexture();
                }
            }
        });
    }

    void Draw(Painter& painter, const Rect& area, const Situation& situation, float scale, float opacity)
    {
        const float centerX = (area.left + area.right) * 0.5f;
        const float centerY = (area.top + area.bottom) * 0.5f;
        const float width = kPictureWidth * scale;
        const bool playStation = menu_keys::ButtonStyle() == Style::PlayStation;
        if (const render::Image* image = playStation ? All().playStation.get() : All().xbox.get())
        {
            const float height = width * static_cast<float>(image->Height()) / static_cast<float>(image->Width());
            painter.DrawImage(Rect::FromSize(centerX - width * 0.5f, centerY - height * 0.5f, width, height), *image,
                              kWhite.Faded(opacity));
        }

        const float side = width * 0.5f + kSideGap * scale;
        const float taken = side + (kButtonCell + 8.0f) * scale;
        DrawSide(painter, kLeftSide, situation, true, centerX - side, centerY, centerX - taken - area.left, scale, opacity);
        DrawSide(painter, kRightSide, situation, false, centerX + side, centerY, area.right - centerX - taken, scale, opacity);
    }
}
