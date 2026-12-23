#include "games/sa/SettingsScreen.h"

#include <plugin.h>
#include <CMenuManager.h>
#include <extensions/Screen.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "core/Input.h"
#include "core/Log.h"
#include "core/Module.h"
#include "core/render/Canvas.h"
#include "core/render/Color.h"
#include "core/render/Image.h"
#include "core/render/Painter.h"
#include "games/sa/Fonts.h"
#include "games/sa/GameSettings.h"
#include "games/sa/Localization.h"
#include "games/sa/Panorama.h"
#include "games/sa/RadioPreview.h"
#include "games/sa/Widgets.h"

namespace parallax::sa::settings_screen
{
    namespace
    {
        using Clock = std::chrono::steady_clock;
        using game_settings::Kind;
        using game_settings::Option;
        using game_settings::Section;
        using game_settings::Tab;
        using localization::Text;
        using localization::Tr;
        using render::Canvas;
        using render::Color;
        using render::Painter;
        using render::Rect;
        using render::TextAlign;
        using render::TextStyle;
        using widgets::kKeyHeight;
        using widgets::kMargin;
        using widgets::Prompt;

        // --- Look ---------------------------------------------------------------------------------

        // The background: a diagonal gradient between two greens of the Definitive Edition menus,
        // deepened so white text stays readable.
        constexpr Color kGreenDark = Color::FromHex(0x2F4A2E);
        constexpr Color kGreenLight = Color::FromHex(0x95B186);
        constexpr Color kWhite = render::colors::kWhite;
        // Text on white: the selected row and the active tab.
        constexpr Color kInk = Color::FromHex(0x16201A);
        constexpr Color kSliderFill = Color::FromHex(0x9FD36E);
        constexpr Color kNote = Color::FromHex(0xD9F2B5);
        constexpr std::uint8_t kDimmedAlpha = 110;

        constexpr float kFadeInMs = 150.0f;

        // Layout in virtual units (1920x1080 reference).
        constexpr float kHeaderTop = 72.0f;
        constexpr float kHeaderSize = 72.0f;

        constexpr float kTabTop = 176.0f;
        constexpr float kTabHeight = 52.0f;
        constexpr float kTabTextSize = 34.0f;
        constexpr float kTabPadding = 28.0f;
        constexpr float kTabSlant = 12.0f;
        constexpr float kTabGap = 8.0f;

        constexpr float kContentTop = 288.0f;
        constexpr float kListWidth = 1080.0f;
        constexpr float kSectionHeight = 56.0f;
        constexpr float kSectionGap = 24.0f;
        constexpr float kSectionTextSize = 40.0f;
        constexpr float kRowHeight = 64.0f;
        constexpr float kRowPitch = 72.0f;
        constexpr float kRowTextSize = 32.0f;
        constexpr float kRowPadding = 24.0f;
        // The selected row's white bar fades out over its last part, past the values.
        constexpr float kRowFadeWidth = 120.0f;

        constexpr float kSliderWidth = 240.0f;
        constexpr float kSliderHeight = 10.0f;
        constexpr float kSliderValueWidth = 64.0f;

        constexpr float kPanelGap = 120.0f;
        constexpr float kPanelTitleSize = 44.0f;
        constexpr float kPanelTitleLineHeight = 52.0f;
        constexpr float kDescriptionSize = 30.0f;
        constexpr float kDescriptionLineHeight = 42.0f;

        // --- State --------------------------------------------------------------------------------

        enum class Confirm
        {
            None,
            RestoreTab,
            RestoreAll,
        };

        struct State
        {
            bool open = false;
            Host host = Host::StartScreen;
            int tab = 0;
            int row = 0;
            float scroll = 0.0f;
            Confirm confirm = Confirm::None;
            Clock::time_point openedAt;
        };

        // Function-local statics, constructed on first use (see Log.cpp for why).
        State& Current()
        {
            static State state;
            return state;
        }

        std::unique_ptr<render::Image>& Background()
        {
            static std::unique_ptr<render::Image> image;
            return image;
        }

        const Tab& CurrentTab()
        {
            return game_settings::Tabs()[Current().tab];
        }

        int RowCount(const Tab& tab)
        {
            int count = 0;
            for (const Section& section : tab.sections)
            {
                count += static_cast<int>(section.options.size());
            }
            return count;
        }

        const Option* RowOption(const Tab& tab, int row)
        {
            for (const Section& section : tab.sections)
            {
                if (row < static_cast<int>(section.options.size()))
                {
                    return &section.options[row];
                }
                row -= static_cast<int>(section.options.size());
            }
            return nullptr;
        }

        // --- Layout -------------------------------------------------------------------------------

        // One line of the list: a section header (option == nullptr) or an option's row. `top` is
        // measured from the top of the whole list, before scrolling.
        struct Line
        {
            const Section* section;
            const Option* option;
            int row;
            float top;
            float height;
        };

        std::vector<Line> LayOut(const Tab& tab)
        {
            std::vector<Line> lines;
            float y = 0.0f;
            int row = 0;
            for (const Section& section : tab.sections)
            {
                if (!lines.empty())
                {
                    y += kSectionGap;
                }
                lines.push_back({&section, nullptr, -1, y, kSectionHeight});
                y += kSectionHeight;
                for (const Option& option : section.options)
                {
                    lines.push_back({&section, &option, row++, y, kRowHeight});
                    y += kRowPitch;
                }
            }
            return lines;
        }

        float ListBottom(const Canvas& canvas)
        {
            return canvas.Height() - kMargin - kKeyHeight - 48.0f;
        }

        // Scrolls just enough to show the selected row, and its section header when it is the first
        // row of a section.
        void ScrollToSelection(const std::vector<Line>& lines, float visibleHeight)
        {
            State& state = Current();
            const float contentHeight = lines.empty() ? 0.0f : lines.back().top + lines.back().height;
            for (std::size_t i = 0; i < lines.size(); ++i)
            {
                if (lines[i].row != state.row)
                {
                    continue;
                }
                const float top = i > 0 && !lines[i - 1].option ? lines[i - 1].top : lines[i].top;
                const float bottom = lines[i].top + lines[i].height;
                if (top < state.scroll)
                {
                    state.scroll = top;
                }
                if (bottom > state.scroll + visibleHeight)
                {
                    state.scroll = bottom - visibleHeight;
                }
                break;
            }
            state.scroll = std::clamp(state.scroll, 0.0f, std::max(0.0f, contentHeight - visibleHeight));
        }

        // --- Drawing ------------------------------------------------------------------------------

        Color Mix(Color a, Color b, float t)
        {
            const auto channel = [t](std::uint8_t from, std::uint8_t to) {
                return static_cast<std::uint8_t>(from + (to - from) * t + 0.5f);
            };
            return {channel(a.r, b.r), channel(a.g, b.g), channel(a.b, b.b), channel(a.a, b.a)};
        }

        void DrawBackground(Painter& painter, float opacity)
        {
            const Canvas& canvas = painter.GetCanvas();
            // Light at the top right, dark at the bottom left. The gradient is linear across the
            // screen, so the four corners describe it exactly.
            const auto at = [opacity](float t) { return Mix(kGreenDark, kGreenLight, t).Faded(opacity); };
            painter.FillRect({0.0f, 0.0f, canvas.Width(), canvas.Height()}, at(0.4f), at(1.0f), at(0.6f), at(0.0f));

            // The silhouettes sit in the bottom-right corner at their own size, whatever the screen's shape.
            if (const render::Image* image = Background().get())
            {
                const float width = static_cast<float>(image->Width());
                const float height = static_cast<float>(image->Height());
                painter.DrawImage({canvas.Width() - width, canvas.Height() - height, canvas.Width(), canvas.Height()},
                                  *image, kWhite.Faded(opacity));
            }
        }

        void DrawHeader(Painter& painter, float opacity)
        {
            static constexpr Text kSettings{"SETTINGS", "PARAMÈTRES", "EINSTELLUNGEN", "IMPOSTAZIONI", "AJUSTES"};
            painter.DrawString({kMargin, kHeaderTop}, Tr(kSettings),
                               {fonts::Heading(), kHeaderSize, kWhite.Faded(opacity), 0.02f});
        }

        // [Q] TAB TAB TAB [E]: slanted chips, the active one white.
        void DrawTabs(Painter& painter, float opacity)
        {
            const float centerY = kTabTop + kTabHeight * 0.5f;
            float x = kMargin;
            const float qWidth = widgets::KeyWidth(painter, "Q");
            widgets::DrawKey(painter, x + qWidth, centerY, "Q", opacity);
            x += qWidth + 16.0f;

            const auto tabs = game_settings::Tabs();
            for (int i = 0; i < static_cast<int>(tabs.size()); ++i)
            {
                const bool active = i == Current().tab;
                const TextStyle style{fonts::Heading(), kTabTextSize, (active ? kInk : kWhite).Faded(opacity), 0.04f};
                const std::string_view title = Tr(tabs[i].title);
                const float width = painter.MeasureString(title, style) + kTabPadding * 2.0f;
                const Color fill = active ? kWhite : render::colors::kBlack.WithAlpha(70);
                painter.FillQuad({x + kTabSlant, kTabTop}, {x + width + kTabSlant, kTabTop},
                                 {x + width, kTabTop + kTabHeight}, {x, kTabTop + kTabHeight}, fill.Faded(opacity));
                painter.DrawStringInRect({x + kTabSlant * 0.5f, kTabTop, x + width + kTabSlant * 0.5f, kTabTop + kTabHeight},
                                         title, style);
                x += width + kTabGap;
            }

            x += 8.0f;
            widgets::DrawKey(painter, x + widgets::KeyWidth(painter, "E"), centerY, "E", opacity);
        }

        void DrawValue(Painter& painter, const Option& option, const Rect& row, Color ink, float opacity)
        {
            const float right = row.right - kRowFadeWidth - 16.0f;
            const float centerY = (row.top + row.bottom) * 0.5f;
            const TextStyle style{fonts::TextMedium(), kRowTextSize, ink, 0.0f};

            switch (option.kind)
            {
            case Kind::Slider: {
                const int step = option.get ? option.get() : 0;
                painter.DrawStringInRect({right - kSliderValueWidth, row.top, right, row.bottom}, std::to_string(step),
                                         style, TextAlign::Right);
                const float trackRight = right - kSliderValueWidth - 8.0f;
                const Rect track{trackRight - kSliderWidth, centerY - kSliderHeight * 0.5f, trackRight,
                                 centerY + kSliderHeight * 0.5f};
                painter.FillRoundedRect(track, kSliderHeight * 0.5f, ink.WithAlpha(ink.a / 4));
                if (step > 0)
                {
                    const float filled = kSliderWidth * static_cast<float>(step) / game_settings::kSliderSteps;
                    painter.FillRoundedRect({track.left, track.top, track.left + filled, track.bottom},
                                            kSliderHeight * 0.5f, kSliderFill.WithAlpha(ink.a));
                }
                break;
            }
            case Kind::Toggle:
            case Kind::Choice: {
                const int value = option.get ? option.get() : 0;
                static constexpr Text kOn{"On", "Activé", "An", "Attivo", "Sí"};
                static constexpr Text kOff{"Off", "Désactivé", "Aus", "Disattivo", "No"};
                const std::string text = option.kind == Kind::Choice ? game_settings::ChoiceName(option, value)
                                                                     : std::string(Tr(value != 0 ? kOn : kOff));
                // < value >
                painter.DrawStringInRect({right - 24.0f, row.top, right, row.bottom}, ">", style, TextAlign::Right);
                const float textRight = right - 40.0f;
                painter.DrawStringInRect({textRight - 400.0f, row.top, textRight, row.bottom}, text, style,
                                         TextAlign::Right);
                const float arrowRight = textRight - painter.MeasureString(text, style) - 16.0f;
                painter.DrawStringInRect({arrowRight - 24.0f, row.top, arrowRight, row.bottom}, "<", style,
                                         TextAlign::Right);
                break;
            }
            case Kind::Link:
                painter.DrawStringInRect({right - 24.0f, row.top, right, row.bottom}, ">", style, TextAlign::Right);
                break;
            }
        }

        void DrawList(Painter& painter, const std::vector<Line>& lines, float opacity)
        {
            const Canvas& canvas = painter.GetCanvas();
            const float left = kMargin;
            const float right = kMargin + kListWidth;
            const float bottom = ListBottom(canvas);
            const State& state = Current();

            for (const Line& line : lines)
            {
                const float y = kContentTop + line.top - state.scroll;
                // Without clipping, lines are drawn whole or not at all.
                if (y < kContentTop - 0.5f || y + line.height > bottom + 0.5f)
                {
                    continue;
                }

                if (!line.option)
                {
                    painter.DrawString({left, y + 10.0f}, Tr(line.section->title),
                                       {fonts::Heading(), kSectionTextSize, kWhite.Faded(opacity), 0.03f});
                    continue;
                }

                const Rect row{left, y, right, y + line.height};
                const bool selected = line.row == state.row;
                const bool available = game_settings::IsAvailable(*line.option);
                if (selected)
                {
                    const float solidRight = right - kRowFadeWidth;
                    painter.FillRect({left, row.top, solidRight, row.bottom}, kWhite.Faded(opacity));
                    painter.FillHorizontalGradient({solidRight, row.top, right, row.bottom}, kWhite.Faded(opacity),
                                                   kWhite.WithAlpha(0));
                }

                Color ink = selected ? kInk : kWhite;
                if (!available)
                {
                    ink = ink.WithAlpha(kDimmedAlpha);
                }
                ink = ink.Faded(opacity);

                painter.DrawStringInRect({left + kRowPadding, row.top, right, row.bottom}, Tr(line.option->label),
                                         {fonts::TextMedium(), kRowTextSize, ink, 0.0f}, TextAlign::Left);
                DrawValue(painter, *line.option, row, ink, opacity);

                const float separatorY = row.bottom + (kRowPitch - kRowHeight) * 0.5f;
                painter.FillRect({left, separatorY - 1.0f, right, separatorY + 1.0f}, kWhite.WithAlpha(50).Faded(opacity));
            }

            // A scrollbar, when the list is taller than the space for it.
            const float visible = bottom - kContentTop;
            const float content = lines.empty() ? 0.0f : lines.back().top + lines.back().height;
            if (content > visible + 0.5f)
            {
                const float x = right + 24.0f;
                painter.FillRoundedRect({x, kContentTop, x + 6.0f, bottom}, 3.0f, kWhite.WithAlpha(50).Faded(opacity));
                const float thumbHeight = visible * visible / content;
                const float thumbTop = kContentTop + (visible - thumbHeight) * (state.scroll / (content - visible));
                painter.FillRoundedRect({x, thumbTop, x + 6.0f, thumbTop + thumbHeight}, 3.0f, kWhite.Faded(opacity));
            }
        }

        // The selected option's name, an underline, its description and its note.
        void DrawPanel(Painter& painter, const Option& option, float opacity)
        {
            const Canvas& canvas = painter.GetCanvas();
            const float left = kMargin + kListWidth + kPanelGap;
            const float width = canvas.Width() - kMargin - left;

            // Long names (German ones, say) wrap onto a second line; the rest moves down with them.
            float y = widgets::DrawParagraph(painter, {left, kContentTop + 10.0f}, width,
                                             localization::Upper(Tr(option.label)),
                                             {fonts::Heading(), kPanelTitleSize, kWhite.Faded(opacity), 0.03f},
                                             kPanelTitleLineHeight);
            const float underline = y + 2.0f;
            painter.FillRect({left, underline, left + width, underline + 3.0f}, kWhite.WithAlpha(150).Faded(opacity));

            y = widgets::DrawParagraph(painter, {left, underline + 28.0f}, width, Tr(option.description),
                                       {fonts::Text(), kDescriptionSize, kWhite.Faded(opacity), 0.0f},
                                       kDescriptionLineHeight);
            if (!option.note.english.empty())
            {
                widgets::DrawParagraph(painter, {left, y + 16.0f}, width, Tr(option.note),
                                       {fonts::TextMedium(), kDescriptionSize, kNote.Faded(opacity), 0.0f},
                                       kDescriptionLineHeight);
            }
        }

        std::span<const Prompt> CurrentPrompts()
        {
            static constexpr Text kRestoreAll{"RESTORE ALL", "TOUT RÉINITIALISER", "ALLES ZURÜCKSETZEN",
                                              "RIPRISTINA TUTTO", "RESTABLECER TODO"};
            static constexpr Text kRestoreDefaults{"RESTORE DEFAULTS", "VALEURS PAR DÉFAUT", "STANDARDWERTE",
                                                   "VALORI PREDEFINITI", "VALORES PREDETERMINADOS"};
            static constexpr Text kApply{"APPLY", "APPLIQUER", "ÜBERNEHMEN", "APPLICA", "APLICAR"};
            static constexpr Text kBack{"BACK", "RETOUR", "ZURÜCK", "INDIETRO", "ATRÁS"};
            static constexpr Text kRestoreTabQuestion{
                "RESTORE THIS TAB'S DEFAULTS?", "RÉINITIALISER CET ONGLET\u00A0?", "DIESEN TAB ZURÜCKSETZEN?",
                "RIPRISTINARE QUESTA SCHEDA?", "¿RESTABLECER ESTA PESTAÑA?"};
            static constexpr Text kRestoreAllQuestion{
                "RESTORE ALL SETTINGS?", "RÉINITIALISER TOUS LES PARAMÈTRES\u00A0?", "ALLE EINSTELLUNGEN ZURÜCKSETZEN?",
                "RIPRISTINARE TUTTE LE IMPOSTAZIONI?", "¿RESTABLECER TODOS LOS AJUSTES?"};
            static constexpr Text kYes{"YES", "OUI", "JA", "SÌ", "SÍ"};
            static constexpr Text kNo{"NO", "NON", "NEIN", "NO", "NO"};

            static constexpr std::array<Prompt, 3> kNormal{{
                {kRestoreAll, "R"},
                {kRestoreDefaults, "DEL"},
                {kBack, "BACKSPACE"},
            }};
            // While a value is picked that still has to be applied.
            static constexpr std::array<Prompt, 4> kPending{{
                {kApply, "ENTER"},
                {kRestoreAll, "R"},
                {kRestoreDefaults, "DEL"},
                {kBack, "BACKSPACE"},
            }};
            static constexpr std::array<Prompt, 3> kConfirmTab{{
                {kRestoreTabQuestion},
                {kYes, "ENTER"},
                {kNo, "BACKSPACE"},
            }};
            static constexpr std::array<Prompt, 3> kConfirmAll{{
                {kRestoreAllQuestion},
                {kYes, "ENTER"},
                {kNo, "BACKSPACE"},
            }};
            switch (Current().confirm)
            {
            case Confirm::RestoreTab:
                return kConfirmTab;
            case Confirm::RestoreAll:
                return kConfirmAll;
            case Confirm::None:
                break;
            }
            const Option* option = RowOption(CurrentTab(), Current().row);
            if (option && game_settings::IsPending(*option))
            {
                return kPending;
            }
            return kNormal;
        }

        // --- Input --------------------------------------------------------------------------------

        // A picked value lasts only while its row is selected, as in the stock menu: leaving the row
        // without applying it brings back the value in use.
        void CancelPending()
        {
            if (const Option* option = RowOption(CurrentTab(), Current().row))
            {
                game_settings::Cancel(*option);
            }
        }

        void Close()
        {
            CancelPending();
            radio_preview::Stop();
            game_settings::SaveIfChanged();
            Current().open = false;
            input::Consume();
            log::Info("Settings closed");
        }

        void SwitchTab(int delta)
        {
            CancelPending();
            State& state = Current();
            const int count = static_cast<int>(game_settings::Tabs().size());
            state.tab = (state.tab + delta + count) % count;
            state.row = 0;
            state.scroll = 0.0f;
        }

        void HandleInput()
        {
            State& state = Current();
            if (!state.open)
            {
                return;
            }
            // Settings belong to the screen they were opened from; if it is gone, so are they.
            const bool inMenu = FrontEndMenuManager.m_bMenuActive;
            if (state.host == Host::PauseMenu ? !inMenu : !panorama::IsActive())
            {
                Close();
                return;
            }
            // A stock menu page over the start screen gets the keys, not us.
            if (state.host == Host::StartScreen && inMenu)
            {
                return;
            }

            game_settings::SaveWhenIdle();

            if (CurrentTab().playsRadio)
            {
                radio_preview::Play();
            }
            else
            {
                radio_preview::Stop();
            }

            const bool back = input::Pressed(VK_BACK) || input::Pressed(VK_ESCAPE);
            const Tab& tab = CurrentTab();

            if (state.confirm != Confirm::None)
            {
                if (input::Pressed(VK_RETURN))
                {
                    if (state.confirm == Confirm::RestoreAll)
                    {
                        game_settings::RestoreAll();
                    }
                    else
                    {
                        game_settings::Restore(tab);
                    }
                    state.confirm = Confirm::None;
                }
                else if (back)
                {
                    state.confirm = Confirm::None;
                }
                return;
            }

            if (back)
            {
                Close();
                return;
            }
            if (input::Pressed('Q'))
            {
                SwitchTab(-1);
                return;
            }
            if (input::Pressed('E'))
            {
                SwitchTab(1);
                return;
            }
            if (input::Pressed('R'))
            {
                CancelPending();
                state.confirm = Confirm::RestoreAll;
                return;
            }
            if (input::Pressed(VK_DELETE))
            {
                CancelPending();
                state.confirm = Confirm::RestoreTab;
                return;
            }

            const int rows = RowCount(tab);
            if (rows > 0)
            {
                if (input::PressedOrRepeated(VK_UP))
                {
                    CancelPending();
                    state.row = (state.row - 1 + rows) % rows;
                }
                if (input::PressedOrRepeated(VK_DOWN))
                {
                    CancelPending();
                    state.row = (state.row + 1) % rows;
                }
            }

            const Option* option = RowOption(tab, state.row);
            if (!option || option->kind == Kind::Link || !option->get)
            {
                return;
            }
            if (input::PressedOrRepeated(VK_LEFT))
            {
                game_settings::Change(*option, option->get() - 1);
            }
            else if (input::PressedOrRepeated(VK_RIGHT))
            {
                game_settings::Change(*option, option->get() + 1);
            }
            else if (input::Pressed(VK_RETURN) && option->apply)
            {
                game_settings::Apply(*option);
            }
            else if (input::Pressed(VK_RETURN) && option->kind != Kind::Slider)
            {
                game_settings::Change(*option, option->get() + 1);
            }
        }
    }

    void Install()
    {
        Background() = render::Image::Load(AssetDirectory() / "ui" / "settings-silhouettes.png");

        // The texture belongs to RenderWare and must be freed before it shuts down.
        plugin::Events::shutdownRwEvent += [] {
            if (Background())
            {
                Background()->ReleaseTexture();
            }
        };
        plugin::Events::drawingEvent += [] { Draw(); };
        plugin::Events::gameProcessEvent += [] { HandleInput(); };
    }

    void Open(Host host)
    {
        State& state = Current();
        state.open = true;
        state.host = host;
        state.confirm = Confirm::None;
        state.openedAt = Clock::now();
        input::Consume();
        log::Info("Settings opened");
    }

    bool IsOpen()
    {
        return Current().open;
    }

    void Draw()
    {
        State& state = Current();
        if (!state.open)
        {
            return;
        }
        const float opacity = std::min(
            1.0f, std::chrono::duration<float, std::milli>(Clock::now() - state.openedAt).count() / kFadeInMs);

        const Canvas canvas(SCREEN_WIDTH, SCREEN_HEIGHT);
        Painter painter(canvas);

        const Tab& tab = CurrentTab();
        const std::vector<Line> lines = LayOut(tab);
        ScrollToSelection(lines, ListBottom(canvas) - kContentTop);

        DrawBackground(painter, opacity);
        DrawHeader(painter, opacity);
        DrawTabs(painter, opacity);
        DrawList(painter, lines, opacity);
        if (const Option* option = RowOption(tab, state.row))
        {
            DrawPanel(painter, *option, opacity);
        }
        widgets::DrawPrompts(painter, CurrentPrompts(), opacity);
    }
}
