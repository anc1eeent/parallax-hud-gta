#include "games/sa/ControlsTab.h"

// For the VK_ codes. The min and max macros of <windows.h> would break std::min and std::max.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <format>
#include <optional>
#include <string>
#include <vector>

#include "core/Input.h"
#include "core/render/Canvas.h"
#include "core/render/Color.h"
#include "games/sa/Fonts.h"
#include "games/sa/GameSettings.h"
#include "games/sa/GamepadPicture.h"
#include "games/sa/KeyBindings.h"
#include "games/sa/KeyboardPicture.h"
#include "games/sa/Localization.h"
#include "games/sa/MenuKeys.h"

namespace parallax::sa::controls_tab
{
    namespace
    {
        using Clock = std::chrono::steady_clock;
        using game_settings::Option;
        using key_bindings::Block;
        using key_bindings::Group;
        using key_bindings::Input;
        using key_bindings::Inputs;
        using key_bindings::Line;
        using key_bindings::Situation;
        using keyboard_picture::CapStyle;
        using keyboard_picture::Emphasis;
        using localization::Text;
        using localization::Tr;
        using render::Color;
        using render::Painter;
        using render::Rect;
        using render::TextAlign;
        using render::Vec2;
        using widgets::kInk;
        using widgets::kMargin;
        using gamepad::Button;
        using widgets::Prompt;

        constexpr Color kWhite = render::colors::kWhite;

        // --- Colors, after San Andreas' artwork: greens, the gold of the jewelry, the pink of the clothes ------

        constexpr Color kGreen = Color::FromHex(0x3E9147);
        constexpr Color kGold = Color::FromHex(0xF2C744);
        constexpr Color kPink = Color::FromHex(0xD24560);
        constexpr Color kBlue = Color::FromHex(0x66AEDD);

        struct GroupColors
        {
            Color face;
            Color letter;
        };

        GroupColors ColorsOf(Group group)
        {
            switch (group)
            {
            case Group::Movement:
                return {kGreen, kWhite};
            case Group::Actions:
                return {kGold, kInk};
            case Group::Combat:
                return {kPink, kWhite};
            case Group::Radio:
                return {kBlue, kInk};
            }
            return {kGreen, kWhite};
        }

        constexpr CapStyle kCap{kWhite, Color::FromHex(0x18141A), Color::FromHex(0x1C181E).WithAlpha(230)};
        constexpr CapStyle kSelectedCap{Color::FromHex(0x18141A), kWhite, Color::FromHex(0x18141A)};
        constexpr CapStyle kEmptyCap{Color::FromHex(0xE3E8E0), Color::FromHex(0x5A6358), Color::FromHex(0x8A9487)};

        // --- Layout, in virtual units (1920x1080 reference) ------------------------------------------------

        constexpr float kListWidth = 464.0f;
        constexpr float kListTop = 276.0f;
        constexpr float kSectionHeight = 48.0f;
        constexpr float kSectionGap = 14.0f;
        constexpr float kRowHeight = 46.0f;
        constexpr float kRowPitch = 48.0f;
        constexpr float kRowPadding = 16.0f;

        // The right side is laid out at this size and scaled down where the screen is narrower.
        constexpr float kPictureLeft = kMargin + kListWidth + 80.0f;
        constexpr float kPictureWidth = 1184.0f;
        constexpr float kTitleTop = 248.0f;
        constexpr float kKeyboardTop = 307.0f;
        constexpr float kMouseHeight = 262.0f;
        constexpr float kMouseGap = 36.0f;
        constexpr float kBlocksTop = 610.0f;
        constexpr float kBlockTitleHeight = 36.0f;
        constexpr float kBlockGap = 14.0f;
        constexpr float kLinePitch = 35.0f;
        constexpr float kColumnGap = 26.0f;
        constexpr int kColumnCount = 3;
        constexpr float kCapHeight = 28.0f;
        constexpr float kCapGap = 6.0f;

        // --- State ------------------------------------------------------------------------------------------

        enum class Focus
        {
            List,
            Keys,      // choosing a key to change
            Listening, // waiting for the new key
            Settling,  // waiting until the new key is let go, so it doesn't act in the menu too
        };

        constexpr auto kSettleTime = std::chrono::seconds(1); // at most
        constexpr auto kNoteTime = std::chrono::seconds(8);

        struct State
        {
            Focus focus = Focus::List;
            int row = 0; // in the list: the options first, then the situations
            int situation = 0;
            int column = 0;
            int line = 0; // within the column
            int slot = 0; // within the line: its inputs, then the place for another one
            Clock::time_point listeningSince;
            Clock::time_point settlingSince;
            std::string note;
            Clock::time_point noteSince;
        };

        // A function-local static, constructed on first use (see Log.cpp for why).
        State& Current()
        {
            static State state;
            return state;
        }

        void ShowNote(std::string text)
        {
            Current().note = std::move(text);
            Current().noteSince = Clock::now();
        }

        std::span<const Option> Options()
        {
            return game_settings::Tabs().front().sections.front().options;
        }

        const Situation& CurrentSituation()
        {
            return key_bindings::Situations()[Current().situation];
        }

        int RowCount()
        {
            return static_cast<int>(Options().size() + key_bindings::Situations().size());
        }

        // The option in the selected row, or nullptr on a situation.
        const Option* SelectedOption()
        {
            const std::span<const Option> options = Options();
            return Current().row < static_cast<int>(options.size()) ? &options[Current().row] : nullptr;
        }

        // --- The lines of a situation ---------------------------------------------------------------------

        struct PlacedLine
        {
            const Line* line;
            Group group;
            int column;
            float top; // from the top of the blocks
        };

        struct PlacedBlock
        {
            const Block* block;
            float top;
        };

        struct Placement
        {
            std::vector<PlacedBlock> blocks;
            std::vector<PlacedLine> lines;
        };

        Placement Place(const Situation& situation)
        {
            Placement placement;
            std::array<float, kColumnCount> bottoms{};
            for (const Block& block : situation.blocks)
            {
                float& y = bottoms[block.column];
                if (y > 0.0f)
                {
                    y += kBlockGap;
                }
                placement.blocks.push_back({&block, y});
                y += kBlockTitleHeight;
                for (const Line& line : block.lines)
                {
                    placement.lines.push_back({&line, block.group, block.column, y});
                    y += kLinePitch;
                }
            }
            return placement;
        }

        std::vector<PlacedLine> Column(const Placement& placement, int column)
        {
            std::vector<PlacedLine> lines;
            std::ranges::copy_if(placement.lines, std::back_inserter(lines),
                                 [column](const PlacedLine& line) { return line.column == column; });
            return lines;
        }

        const Line* SelectedLine()
        {
            const State& state = Current();
            const std::vector<PlacedLine> lines = Column(Place(CurrentSituation()), state.column);
            return state.line < static_cast<int>(lines.size()) ? lines[state.line].line : nullptr;
        }

        // How many places of a line can be selected: its inputs, and one more while there is room.
        int SlotCount(const Inputs& inputs)
        {
            return std::min(inputs.count + 1, key_bindings::kPlaceCount);
        }

        // The gamepad takes the place of the keyboard while it is what the player plays with. Its buttons can't be changed
        // here: the game has fixed ones, and GInput has its own settings.
        bool ShowsGamepad()
        {
            constexpr int kGamepadOption = 1; // on the list of options: see GameSettings.cpp
            return Current().focus == Focus::List && (menu_keys::ByGamepad() || Options()[kGamepadOption].get() != 0);
        }

        // --- Input ------------------------------------------------------------------------------------------

        void EnterKeys()
        {
            State& state = Current();
            state.focus = Focus::Keys;
            state.column = 0;
            state.line = 0;
            state.slot = 0;
            state.note.clear();
        }

        void Settle()
        {
            Current().focus = Focus::Settling;
            Current().settlingSince = Clock::now();
        }

        // To the next column in a direction that has lines; the selection stays at about the same height.
        bool MoveToColumn(int direction)
        {
            State& state = Current();
            const Placement placement = Place(CurrentSituation());
            const std::vector<PlacedLine> from = Column(placement, state.column);
            for (int column = state.column + direction; column >= 0 && column < kColumnCount; column += direction)
            {
                const std::vector<PlacedLine> lines = Column(placement, column);
                if (lines.empty())
                {
                    continue;
                }
                const float top = from[state.line].top;
                const auto nearest = std::ranges::min_element(
                    lines, {}, [top](const PlacedLine& line) { return std::abs(line.top - top); });
                state.column = column;
                state.line = static_cast<int>(nearest - lines.begin());
                const int count = key_bindings::InputsOf(nearest->line->action).count;
                state.slot = direction > 0 ? 0 : std::max(0, count - 1);
                return true;
            }
            return false;
        }

        void HandleKeys()
        {
            State& state = Current();
            const std::vector<PlacedLine> lines = Column(Place(CurrentSituation()), state.column);
            const int count = static_cast<int>(lines.size());
            const Inputs inputs = key_bindings::InputsOf(lines[state.line].line->action);
            state.slot = std::min(state.slot, SlotCount(inputs) - 1);

            if (menu_keys::Back())
            {
                state.focus = Focus::List;
                state.note.clear();
                return;
            }
            if (menu_keys::Up() || menu_keys::Down())
            {
                state.line = (state.line + (menu_keys::Down() ? 1 : -1) + count) % count;
                state.slot = 0;
                return;
            }
            if (menu_keys::Right())
            {
                if (state.slot + 1 < SlotCount(inputs))
                {
                    ++state.slot;
                }
                else
                {
                    MoveToColumn(1);
                }
                return;
            }
            if (menu_keys::Left())
            {
                if (state.slot > 0)
                {
                    --state.slot;
                }
                else if (!MoveToColumn(-1))
                {
                    state.focus = Focus::List;
                    state.note.clear();
                }
                return;
            }
            if (menu_keys::Remove() && state.slot < inputs.count)
            {
                key_bindings::Clear(lines[state.line].line->action, inputs.list[state.slot]);
                game_settings::MarkChanged();
                state.slot = std::max(0, state.slot - 1);
                state.note.clear();
                return;
            }
            if (menu_keys::Accept())
            {
                state.focus = Focus::Listening;
                state.listeningSince = Clock::now();
                state.note.clear();
                key_bindings::StartCapture();
            }
        }

        void Listen()
        {
            State& state = Current();
            const Line* line = SelectedLine();
            // Esc is also read directly, so it always works, even if the game believes some key is stuck.
            if (!line || input::Pressed(VK_ESCAPE) || gamepad::Pressed(Button::B))
            {
                Settle();
                return;
            }
            Input taken;
            switch (key_bindings::UpdateCapture(taken))
            {
            case key_bindings::Capture::Waiting:
                return;
            case key_bindings::Capture::Cancelled:
                break;
            case key_bindings::Capture::Refused:
            {
                static constexpr Text kRefused{"The game keeps this key for itself.", "Le jeu se réserve cette touche.",
                                               "Diese Taste behält das Spiel für sich.",
                                               "Il gioco riserva questo tasto per sé.",
                                               "El juego se reserva esta tecla.", "Гра лишає цю клавішу за собою.",
                                               "Игра оставляет эту клавишу за собой.",
                                               "O jogo reserva esta tecla para si.",
                                               "Oyun bu tuşu kendisi için ayırır."};
                ShowNote(std::string(Tr(kRefused)));
                break;
            }
            case key_bindings::Capture::Taken:
            {
                const Inputs inputs = key_bindings::InputsOf(line->action);
                const std::optional<Input> replaced =
                    state.slot < inputs.count ? std::optional(inputs.list[state.slot]) : std::nullopt;
                const std::string losers = key_bindings::Assign(line->action, replaced, taken);
                game_settings::MarkChanged();
                if (!losers.empty())
                {
                    static constexpr Text kTakenFrom{"Taken from: ", "Pris à : ", "Weggenommen von: ", "Tolto a: ",
                                                     "Quitado de: ", "Забрано в дії: ", "Снято с действия: ",
                                                     "Retirado de: ", "Şuradan alındı: "};
                    ShowNote(std::string(Tr(kTakenFrom)) + losers);
                }
                const Inputs now = key_bindings::InputsOf(line->action);
                state.slot = static_cast<int>(std::ranges::find(now, taken) - now.begin());
                break;
            }
            }
            Settle();
        }

        bool HandleList()
        {
            State& state = Current();
            const bool up = menu_keys::Up();
            const bool down = menu_keys::Down();
            if (up || down)
            {
                state.row = (state.row + (down ? 1 : -1) + RowCount()) % RowCount();
                const int situation = state.row - static_cast<int>(Options().size());
                if (situation >= 0)
                {
                    state.situation = situation;
                }
                return true;
            }
            const bool enter = menu_keys::Accept();
            const bool right = menu_keys::Right();
            const bool left = menu_keys::Left();
            if (const Option* option = SelectedOption())
            {
                if (enter || right || left)
                {
                    game_settings::Change(*option, option->get() + (left ? -1 : 1));
                    return true;
                }
            }
            else if ((enter || right) && !ShowsGamepad())
            {
                EnterKeys();
                return true;
            }
            else if (input::Pressed(VK_RETURN)) // the keyboard wants to change its keys
            {
                EnterKeys();
                return true;
            }
            return false;
        }

        // --- Drawing ------------------------------------------------------------------------------------------

        void DrawSectionTitle(Painter& painter, float top, const Text& title, float opacity)
        {
            painter.DrawString({kMargin, top + 6.0f}, Tr(title), {fonts::Heading(), 36.0f, kWhite.Faded(opacity), 0.03f});
        }

        // A ring, filled for the situation the picture shows.
        void DrawDot(Painter& painter, float centerX, float centerY, bool filled, Color color, float opacity)
        {
            constexpr float kRadius = 11.0f;
            const Rect box{centerX - kRadius, centerY - kRadius, centerX + kRadius, centerY + kRadius};
            painter.StrokeRoundedRect(box, kRadius, 2.0f, color.Faded(opacity));
            if (filled)
            {
                painter.FillRoundedRect(box.Inset(4.5f), kRadius - 4.5f, color.Faded(opacity));
            }
        }

        void DrawList(Painter& painter, float opacity)
        {
            const State& state = Current();
            static constexpr Text kSchemeTitle{"CONTROL SCHEME", "MODE DE CONTRÔLE", "STEUERUNG", "SCHEMA DI CONTROLLO",
                                               "ESQUEMA DE CONTROL", "СХЕМА КЕРУВАННЯ", "СХЕМА УПРАВЛЕНИЯ",
                                               "ESQUEMA DE CONTROLE", "KONTROL DÜZENİ"};
            static constexpr Text kSituationsTitle{"KEYS", "TOUCHES", "TASTEN", "TASTI", "TECLAS", "КЛАВІШІ",
                                                   "КЛАВИШИ", "TECLAS", "TUŞLAR"};
            static constexpr Text kButtonsTitle{"BUTTONS", "BOUTONS", "TASTEN", "PULSANTI", "BOTONES", "КНОПКИ", "КНОПКИ",
                                                "BOTÕES", "DÜĞMELER"};

            const std::span<const Option> options = Options();
            const std::span<const Situation> situations = key_bindings::Situations();
            const float right = kMargin + kListWidth;
            float y = kListTop;
            int index = 0;

            const auto drawRow = [&](std::string_view label, const auto& drawValue)
            {
                const Rect row{kMargin, y, right, y + kRowHeight};
                const bool selected = index == state.row;
                if (selected)
                {
                    // Without the focus the bar is only a frame: the selection is among the keys.
                    if (state.focus == Focus::List)
                    {
                        widgets::DrawHighlight(painter, row, 0.55f, opacity);
                    }
                    else
                    {
                        painter.FillRect(row, kWhite.WithAlpha(40).Faded(opacity));
                        painter.StrokeRect(row, 1.5f, kWhite.WithAlpha(120).Faded(opacity));
                    }
                }
                else
                {
                    widgets::DrawLine(painter, row.left, row.right, row.bottom + 1.0f, opacity);
                }
                const bool inked = selected && state.focus == Focus::List;
                painter.DrawStringInRect({row.left + kRowPadding, row.top, row.right, row.bottom}, label,
                                         {fonts::TextMedium(), 26.0f, (inked ? kInk : kWhite).Faded(opacity), 0.0f},
                                         TextAlign::Left);
                drawValue(row, inked ? kInk : kWhite);
                y += kRowPitch;
                ++index;
            };

            DrawSectionTitle(painter, y, kSchemeTitle, opacity);
            y += kSectionHeight;
            for (const Option& option : options)
            {
                const int value = option.get();
                const bool scheme = &option == &options.front();
                // The scheme's row shows its name and number, as in GTA 6: "Default   1 / 3 < >".
                drawRow(scheme ? game_settings::ChoiceName(option, value) : std::string(Tr(option.label)),
                        [&](const Rect& row, Color ink)
                        {
                            const render::TextStyle style{fonts::TextMedium(), 26.0f, ink.Faded(opacity), 0.0f};
                            const float end = row.right - kRowPadding;
                            painter.DrawStringInRect({row.left, row.top, end, row.bottom}, ">", style, TextAlign::Right);
                            painter.DrawStringInRect({row.left, row.top, end - 26.0f, row.bottom}, "<", style,
                                                     TextAlign::Right);
                            painter.DrawStringInRect({row.left, row.top, end - 58.0f, row.bottom},
                                                     scheme ? std::format("{} / {}", value + 1,
                                                                          game_settings::ValueCount(option))
                                                            : game_settings::ValueName(option, value),
                                                     style, TextAlign::Right);
                        });
            }

            y += kSectionGap;
            DrawSectionTitle(painter, y, ShowsGamepad() ? kButtonsTitle : kSituationsTitle, opacity);
            y += kSectionHeight;
            for (const Situation& situation : situations)
            {
                const bool shown = &situation == &situations[state.situation];
                drawRow(Tr(situation.name),
                        [&](const Rect& row, Color ink)
                        {
                            const float centerY = (row.top + row.bottom) * 0.5f;
                            const float centerX = row.right - kRowPadding - 11.0f;
                            DrawDot(painter, centerX, centerY, shown, ink, opacity);
                            if (!ShowsGamepad() && key_bindings::HasUnsetAction(situation))
                            {
                                const Rect badge = Rect::FromSize(centerX - 48.0f, centerY - 12.0f, 24.0f, 24.0f);
                                painter.FillRoundedRect(badge, 5.0f, kPink.Faded(opacity));
                                painter.DrawStringInRect(badge, "!", {fonts::HeadingBold(), 20.0f, kWhite.Faded(opacity), 0.0f});
                            }
                        });
            }

            painter.DrawString({kMargin, y + 14.0f}, std::format("{} / {}", state.row + 1, RowCount()),
                               {fonts::Text(), 24.0f, kWhite.WithAlpha(190).Faded(opacity), 0.0f});
        }

        // Where the right side starts and how much smaller than designed it is.
        struct Frame
        {
            float left;
            float scale;

            float X(float x) const
            {
                return left + x * scale;
            }
            // Vertical positions are designed for the whole screen and scaled from the top of the right side.
            float Y(float y) const
            {
                return kTitleTop + (y - kTitleTop) * scale;
            }
        };

        Frame FrameFor(const render::Canvas& canvas)
        {
            const float available = canvas.Width() - kMargin - kPictureLeft;
            const float scale = std::min(1.0f, available / kPictureWidth);
            return {kPictureLeft + (available - kPictureWidth * scale) * 0.5f, scale};
        }

        // 0 to 1 and back, about once a second: for whatever is waiting for a key.
        float Pulse()
        {
            const float seconds = std::chrono::duration<float>(Clock::now() - Current().listeningSince).count();
            return 0.5f + 0.5f * std::cos(seconds * 6.0f);
        }

        // The situation's name, tied to the picture below by a line.
        void DrawSituationName(Painter& painter, const Frame& frame, float center, float pictureTop, float opacity)
        {
            painter.DrawString({center, frame.Y(kTitleTop)}, localization::Capitals(Tr(CurrentSituation().name)),
                               {fonts::Heading(), 38.0f * frame.scale, kWhite.Faded(opacity), 0.03f}, TextAlign::Center);
            painter.FillVerticalGradient({center - 1.0f, frame.Y(kTitleTop + 36.0f), center + 1.0f, pictureTop - 4.0f},
                                         kWhite.WithAlpha(190).Faded(opacity), kWhite.WithAlpha(90).Faded(opacity));
        }

        void DrawGamepad(Painter& painter, const Frame& frame, float opacity)
        {
            static constexpr Text kHint{
                "If some buttons don't work in the game, get the free mod GInput: the game itself barely knows gamepads.",
                "Si des boutons ne marchent pas en jeu, installez le mod gratuit GInput\u00A0: le jeu connaît mal les manettes.",
                "Wenn Tasten im Spiel nicht gehen, hilft die kostenlose Mod GInput: Das Spiel selbst kennt Gamepads kaum.",
                "Se alcuni pulsanti non funzionano nel gioco, prova la mod gratuita GInput: il gioco conosce poco i controller.",
                "Si algún botón no funciona en el juego, usa el mod gratuito GInput: el juego apenas conoce los mandos.",
                "Якщо якісь кнопки в грі не працюють, поставте безкоштовний мод GInput: сама гра майже не знає геймпадів.",
                "Если какие-то кнопки в игре не работают, поставьте бесплатный мод GInput: сама игра почти не знает геймпадов.",
                "Se algum botão não funcionar no jogo, use o mod gratuito GInput: o jogo em si quase não conhece "
                "controles.",
                "Oyunda bazı düğmeler çalışmıyorsa ücretsiz GInput modunu kurun: oyun tek başına oyun kumandalarını "
                "pek tanımaz."};
            static constexpr Text kNotConnected{
                "No gamepad is connected. The menus show its buttons as soon as you press one.",
                "Aucune manette n'est connectée. Les menus affichent ses boutons dès que vous en pressez un.",
                "Kein Gamepad ist angeschlossen. Die Menüs zeigen seine Tasten, sobald du eine drückst.",
                "Nessun controller è collegato. I menu mostrano i suoi pulsanti appena ne premi uno.",
                "No hay ningún mando conectado. Los menús muestran sus botones en cuanto pulsas uno.",
                "Геймпад не підключено. Меню покажуть його кнопки, щойно ви натиснете одну з них.",
                "Геймпад не подключён. Меню покажут его кнопки, как только вы нажмёте одну из них.",
                "Nenhum controle está conectado. Os menus mostram os botões dele assim que você apertar um.",
                "Bağlı oyun kumandası yok. Bir düğmeye bastığınız anda menüler kumanda simgelerini gösterir."};
            const float right = painter.GetCanvas().Width() - 40.0f;
            const Rect area{frame.left - 50.0f * frame.scale, frame.Y(kTitleTop + 60.0f), right, frame.Y(900.0f)};
            const float center = (area.left + area.right) * 0.5f;
            const float pictureTop = (area.top + area.bottom) * 0.5f - 215.0f * frame.scale;
            DrawSituationName(painter, frame, center, pictureTop, opacity);
            gamepad_picture::Draw(painter, area, CurrentSituation(), frame.scale, opacity);
            const menu_keys::Kind kind = menu_keys::GamepadKind();
            if (kind != menu_keys::Kind::GInput)
            {
                painter.DrawString({center, area.bottom + 6.0f}, Tr(kind == menu_keys::Kind::None ? kNotConnected : kHint),
                                   {fonts::Text(), 22.0f * frame.scale, kWhite.WithAlpha(200).Faded(opacity), 0.0f},
                                   TextAlign::Center);
            }
        }

        void DrawPicture(Painter& painter, const Frame& frame, const Placement& placement, float opacity)
        {
            struct Used
            {
                Input input;
                Group group;
                bool selected;
            };
            const State& state = Current();
            const Line* selected = state.focus == Focus::List ? nullptr : SelectedLine();
            std::vector<Used> used;
            for (const PlacedLine& line : placement.lines)
            {
                for (const Input& input : key_bindings::InputsOf(line.line->action))
                {
                    // A key can be on two lines; the selected one decides its color.
                    const auto same = std::ranges::find(used, input, &Used::input);
                    if (same == used.end())
                    {
                        used.push_back({input, line.group, line.line == selected});
                    }
                    else if (line.line == selected)
                    {
                        *same = {input, line.group, true};
                    }
                }
            }
            const auto marks = [&](const Input& input) -> std::optional<keyboard_picture::Mark>
            {
                const auto found = std::ranges::find(used, input, &Used::input);
                if (found == used.end())
                {
                    return std::nullopt;
                }
                const GroupColors colors = ColorsOf(found->group);
                const Emphasis emphasis = !selected         ? Emphasis::Normal
                                          : found->selected ? Emphasis::Strong
                                                            : Emphasis::Faint;
                return keyboard_picture::Mark{colors.face, colors.letter, emphasis};
            };

            const float mouseHeight = kMouseHeight * frame.scale;
            const float mouseWidth = mouseHeight * keyboard_picture::kMouseProportion;
            const float keyboardWidth = kPictureWidth * frame.scale - mouseWidth - kMouseGap * frame.scale;
            const float keyboardHeight = keyboard_picture::KeyboardHeight(keyboardWidth);
            const float top = frame.Y(kKeyboardTop);

            DrawSituationName(painter, frame, frame.left + keyboardWidth * 0.5f, top, opacity);

            keyboard_picture::DrawKeyboard(painter, {frame.left, top}, keyboardWidth, marks, opacity);
            keyboard_picture::DrawMouse(
                painter, {frame.left + kPictureWidth * frame.scale - mouseWidth, top + (keyboardHeight - mouseHeight) * 0.5f},
                mouseHeight, marks, opacity);
        }

        void DrawLine(Painter& painter, const Frame& frame, const PlacedLine& placed, bool selected, float opacity)
        {
            const State& state = Current();
            const float s = frame.scale;
            const float width = (kPictureWidth - kColumnGap * (kColumnCount - 1)) / kColumnCount;
            const float left = frame.X(placed.column * (width + kColumnGap));
            const float top = frame.Y(kBlocksTop + placed.top);
            const Rect row = Rect::FromSize(left, top, width * s, (kLinePitch - 2.0f) * s);
            if (selected)
            {
                painter.FillRect(row, kWhite.Faded(opacity));
            }
            else
            {
                widgets::DrawLine(painter, row.left, row.right, row.bottom + 1.0f, opacity * 0.7f);
            }

            // The caps, from the right edge inwards.
            const Inputs inputs = key_bindings::InputsOf(placed.line->action);
            const float capHeight = kCapHeight * s;
            const float capTop = row.top + (row.Height() - capHeight) * 0.5f;
            const bool listening = selected && state.focus == Focus::Listening;
            const int slots = selected ? SlotCount(inputs) : inputs.count;
            float right = row.right - 4.0f * s;
            for (int slot = slots - 1; slot >= 0; --slot)
            {
                const bool empty = slot >= inputs.count;
                const bool chosen = selected && slot == state.slot;
                const CapStyle& style = chosen ? kSelectedCap : empty ? kEmptyCap : kCap;
                if (chosen && listening)
                {
                    right -= keyboard_picture::TextCapWidth(painter, "...", capHeight);
                    keyboard_picture::DrawTextCap(painter, {right, capTop}, "...", capHeight, style,
                                                  opacity * (0.35f + 0.65f * Pulse()));
                }
                else if (empty)
                {
                    right -= keyboard_picture::TextCapWidth(painter, "+", capHeight);
                    keyboard_picture::DrawTextCap(painter, {right, capTop}, "+", capHeight, style, opacity);
                }
                else
                {
                    right -= keyboard_picture::CapWidth(painter, inputs.list[slot], capHeight);
                    keyboard_picture::DrawCap(painter, {right, capTop}, inputs.list[slot], capHeight, style, opacity);
                }
                right -= kCapGap * s;
            }
            if (slots == 0)
            {
                static constexpr Text kNotSet{"NOT SET", "NON DÉFINI", "NICHT BELEGT", "NON IMPOSTATO", "SIN ASIGNAR",
                                              "НЕ ЗАДАНО", "НЕ ЗАДАНО", "SEM TECLA", "ATANMAMIŞ"};
                const render::TextStyle style{fonts::Heading(), 24.0f * s, kGold.Faded(opacity), 0.04f};
                painter.DrawStringInRect({row.left, row.top, right, row.bottom}, Tr(kNotSet), style, TextAlign::Right);
                right -= painter.MeasureString(Tr(kNotSet), style) + kCapGap * s;
            }

            // Long names shrink rather than run into the caps.
            const std::string_view label = Tr(placed.line->label);
            render::TextStyle style{fonts::Text(), 23.0f * s, (selected ? kInk : kWhite).Faded(opacity), 0.0f};
            const float labelLeft = row.left + 10.0f * s;
            const float room = right - labelLeft - 6.0f * s;
            const float needed = painter.MeasureString(label, style);
            if (needed > room)
            {
                style.size *= std::max(0.7f, room / needed);
            }
            painter.DrawStringInRect({labelLeft, row.top, right, row.bottom}, label, style, TextAlign::Left);
        }

        void DrawBlocks(Painter& painter, const Frame& frame, const Placement& placement, float opacity)
        {
            const float width = (kPictureWidth - kColumnGap * (kColumnCount - 1)) / kColumnCount;
            for (const PlacedBlock& placed : placement.blocks)
            {
                const float left = frame.X(placed.block->column * (width + kColumnGap));
                const float top = frame.Y(kBlocksTop + placed.top);
                // The square is the legend: the block's keys have this color at the bottom.
                const float size = 20.0f * frame.scale;
                const float ring = 2.5f * frame.scale;
                const Rect square = Rect::FromSize(left + 2.0f, top, size, size);
                painter.FillRoundedRect(square.Inset(-ring), 4.0f * frame.scale + ring, kWhite.Faded(opacity));
                painter.FillRoundedRect(square, 4.0f * frame.scale,
                                        ColorsOf(placed.block->group).face.Faded(opacity));
                painter.DrawString({left + size + 14.0f * frame.scale, top}, Tr(placed.block->title),
                                   {fonts::Heading(), 28.0f * frame.scale, kWhite.Faded(opacity), 0.04f});
            }
            const Line* selected = Current().focus == Focus::List ? nullptr : SelectedLine();
            for (const PlacedLine& line : placement.lines)
            {
                DrawLine(painter, frame, line, line.line == selected, opacity);
            }
        }
    }

    void Reset()
    {
        Current() = {};
    }

    bool HandleInput()
    {
        State& state = Current();
        switch (state.focus)
        {
        case Focus::List:
            return HandleList();
        case Focus::Keys:
            HandleKeys();
            return true;
        case Focus::Listening:
            Listen();
            return true;
        case Focus::Settling:
            if ((!key_bindings::AnythingDown() && !input::IsDown(VK_ESCAPE)) ||
                Clock::now() - state.settlingSince > kSettleTime)
            {
                state.focus = Focus::Keys;
            }
            return true;
        }
        return false;
    }

    void Draw(Painter& painter, float opacity)
    {
        DrawList(painter, opacity);

        const Frame frame = FrameFor(painter.GetCanvas());
        if (ShowsGamepad())
        {
            DrawGamepad(painter, frame, opacity);
            return;
        }
        const Placement placement = Place(CurrentSituation());
        DrawPicture(painter, frame, placement, opacity);
        DrawBlocks(painter, frame, placement, opacity);

        // A note about the last change, on the line of the prompts.
        const State& state = Current();
        if (!state.note.empty() && Clock::now() - state.noteSince < kNoteTime)
        {
            const float bottom = painter.GetCanvas().Height() - kMargin;
            painter.DrawStringInRect({frame.left, bottom - widgets::kKeyHeight, frame.left + 700.0f, bottom}, state.note,
                                     {fonts::TextMedium(), 24.0f, kGold.Faded(opacity), 0.0f}, TextAlign::Left);
        }
    }

    std::span<const Prompt> Prompts()
    {
        static constexpr Text kChangeKeys{"CHANGE KEYS", "CHANGER LES TOUCHES", "TASTEN ÄNDERN", "CAMBIA TASTI",
                                          "CAMBIAR TECLAS", "ЗМІНИТИ КЛАВІШІ", "ИЗМЕНИТЬ КЛАВИШИ", "MUDAR TECLAS",
                                          "TUŞLARI DEĞİŞTİR"};
        static constexpr Text kChange{"CHANGE", "CHANGER", "ÄNDERN", "CAMBIA", "CAMBIAR", "ЗМІНИТИ", "ИЗМЕНИТЬ",
                                      "MUDAR", "DEĞİŞTİR"};
        static constexpr Text kAdd{"ADD", "AJOUTER", "HINZUFÜGEN", "AGGIUNGI", "AÑADIR", "ДОДАТИ", "ДОБАВИТЬ",
                                   "ADICIONAR", "EKLE"};
        static constexpr Text kClear{"CLEAR", "EFFACER", "LÖSCHEN", "RIMUOVI", "QUITAR", "ОЧИСТИТИ", "ОЧИСТИТЬ",
                                     "LIMPAR", "TEMİZLE"};
        static constexpr Text kRestoreAll{"RESTORE ALL", "TOUT RÉINITIALISER", "ALLES ZURÜCKSETZEN", "RIPRISTINA TUTTO",
                                          "RESTABLECER TODO", "СКИНУТИ ВСЕ", "СБРОСИТЬ ВСЁ", "RESTAURAR TUDO",
                                          "TÜMÜNÜ SIFIRLA"};
        static constexpr Text kRestoreDefaults{"RESTORE DEFAULTS", "VALEURS PAR DÉFAUT", "STANDARDWERTE",
                                               "VALORI PREDEFINITI", "VALORES PREDETERMINADOS", "СКИНУТИ ВКЛАДКУ",
                                               "СБРОСИТЬ ВКЛАДКУ", "RESTAURAR PADRÕES", "VARSAYILANLARI YÜKLE"};
        static constexpr Text kBack{"BACK", "RETOUR", "ZURÜCK", "INDIETRO", "ATRÁS", "НАЗАД", "НАЗАД", "VOLTAR",
                                    "GERİ"};
        static constexpr Text kPressKey{"PRESS A KEY OR A MOUSE BUTTON", "APPUYEZ SUR UNE TOUCHE OU UN BOUTON",
                                        "TASTE ODER MAUSTASTE DRÜCKEN", "PREMI UN TASTO O UN PULSANTE DEL MOUSE",
                                        "PULSA UNA TECLA O UN BOTÓN DEL RATÓN", "НАТИСНІТЬ КЛАВІШУ АБО КНОПКУ МИШІ",
                                        "НАЖМИТЕ КЛАВИШУ ИЛИ КНОПКУ МЫШИ", "PRESSIONE UMA TECLA OU UM BOTÃO DO MOUSE",
                                        "BİR TUŞA VEYA FARE DÜĞMESİNE BASIN"};
        static constexpr Text kCancel{"CANCEL", "ANNULER", "ABBRECHEN", "ANNULLA", "CANCELAR", "СКАСУВАТИ", "ОТМЕНА",
                                      "CANCELAR", "İPTAL"};

        static constexpr std::array<Prompt, 3> kOnOption{{
            {kRestoreAll, "R", Button::Y},
            {kRestoreDefaults, "DEL", Button::X},
            {kBack, "BACKSPACE", Button::B},
        }};
        static constexpr std::array<Prompt, 4> kOnSituation{{
            {kChangeKeys, "ENTER"},
            {kRestoreAll, "R", Button::Y},
            {kRestoreDefaults, "DEL", Button::X},
            {kBack, "BACKSPACE", Button::B},
        }};
        static constexpr std::array<Prompt, 3> kOnKey{{
            {kChange, "ENTER", Button::A},
            {kClear, "DEL", Button::X},
            {kBack, "BACKSPACE", Button::B},
        }};
        static constexpr std::array<Prompt, 2> kOnFreePlace{{
            {kAdd, "ENTER", Button::A},
            {kBack, "BACKSPACE", Button::B},
        }};
        static constexpr std::array<Prompt, 2> kListening{{
            {kPressKey},
            {kCancel, "ESC", Button::B},
        }};

        const State& state = Current();
        if (state.focus == Focus::Listening)
        {
            return kListening;
        }
        if (state.focus == Focus::List)
        {
            if (SelectedOption() || menu_keys::ByGamepad())
            {
                return kOnOption;
            }
            return kOnSituation;
        }
        const Line* line = SelectedLine();
        if (line && state.slot < key_bindings::InputsOf(line->action).count)
        {
            return kOnKey;
        }
        return kOnFreePlace;
    }
}
