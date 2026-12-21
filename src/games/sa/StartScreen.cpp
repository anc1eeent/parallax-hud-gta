#include "games/sa/StartScreen.h"

#include <plugin.h>
#include <CMenuManager.h>
#include <extensions/Screen.h>

#include <algorithm>
#include <array>
#include <span>

#include "core/Log.h"
#include "core/render/Canvas.h"
#include "core/render/Color.h"
#include "core/render/Font.h"
#include "core/render/Painter.h"
#include "games/sa/Fonts.h"
#include "games/sa/Panorama.h"

namespace parallax::sa::start_screen
{
    namespace
    {
        using render::Canvas;
        using render::Color;
        using render::Painter;
        using render::Rect;
        using render::TextAlign;
        using render::TextStyle;

        // Distance from the screen edges, in virtual units.
        constexpr float kMargin = 96.0f;

        constexpr float kFlightMs = 2500.0f;

        // Prototype shot for the Story screen: Downtown from the south-west.
        const panorama::Viewpoint kStoryView{{1300.0f, -1520.0f, 95.0f}, {1560.0f, -1300.0f, 70.0f}};

        constexpr Color kWhite = render::colors::kWhite;
        constexpr Color kDimmed = kWhite.WithAlpha(140);
        constexpr Color kShade = render::colors::kBlack;
        constexpr Color kKeyFace = kWhite;
        constexpr Color kKeyRingColor = Color::FromHex(0x1C181E).WithAlpha(230);
        constexpr Color kKeyLabel = Color::FromHex(0x18141A);
        constexpr Color kHighlight = kWhite.WithAlpha(56);

        // Key caps: a white rounded box with a dark ring and the key's name, as GTA draws them.
        constexpr float kKeyHeight = 40.0f;
        constexpr float kKeyRadius = 7.0f;
        constexpr float kKeyRingWidth = 2.0f;
        constexpr float kKeyPadding = 12.0f;

        // UTF-8 arrows; the fonts include them.
        constexpr const char* kArrowUp = "\xE2\x86\x91";
        constexpr const char* kArrowDown = "\xE2\x86\x93";

        enum class Screen
        {
            Main,
            Story,
        };

        enum class Tab
        {
            Story,
            Extras,
        };

        // A prompt such as "SELECT [ENTER]": a label and one or two keys.
        struct Prompt
        {
            const char* label;
            const char* key;
            const char* secondKey = nullptr;
        };

        Screen gScreen = Screen::Main;
        Tab gTab = Tab::Story;
        int gStoryItem = 0;

        constexpr std::array kStoryItems{"Continue", "Load Game", "New Game"};

        TextStyle KeyLabelStyle()
        {
            return {fonts::HeadingBold(), 26.0f, kKeyLabel, 0.02f};
        }

        TextStyle PromptStyle()
        {
            return {fonts::Heading(), 30.0f, kWhite, 0.04f};
        }

        TextStyle TabStyle(bool active)
        {
            return {fonts::Heading(), 36.0f, active ? kWhite : kDimmed, 0.04f};
        }

        // --- Elements ---------------------------------------------------------------------------

        float KeyWidth(const Painter& painter, const char* key)
        {
            return std::max(kKeyHeight, painter.MeasureString(key, KeyLabelStyle()) + kKeyPadding * 2.0f);
        }

        // A key cap with its right edge at `right` and its vertical center at `centerY`. Returns its width.
        float DrawKey(Painter& painter, float right, float centerY, const char* key)
        {
            const float width = KeyWidth(painter, key);
            const Rect box{right - width, centerY - kKeyHeight * 0.5f, right, centerY + kKeyHeight * 0.5f};
            painter.FillRoundedRect(box, kKeyRadius, kKeyRingColor);
            painter.FillRoundedRect(box.Inset(kKeyRingWidth), kKeyRadius - kKeyRingWidth, kKeyFace);
            painter.DrawStringInRect(box, key, KeyLabelStyle());
            return width;
        }

        // Prompts in a row, right-aligned at the bottom right: "LABEL [KEY]   LABEL [KEY] ...".
        void DrawPrompts(Painter& painter, std::span<const Prompt> prompts)
        {
            const Canvas& canvas = painter.GetCanvas();
            const TextStyle style = PromptStyle();
            const float centerY = canvas.Height() - kMargin - kKeyHeight * 0.5f;
            float right = canvas.Width() - kMargin;

            for (auto it = prompts.rbegin(); it != prompts.rend(); ++it)
            {
                if (it->secondKey)
                {
                    right -= DrawKey(painter, right, centerY, it->secondKey) + 6.0f;
                }
                right -= DrawKey(painter, right, centerY, it->key) + 12.0f;

                const float width = painter.MeasureString(it->label, style);
                painter.DrawStringInRect({right - width, centerY - 20.0f, right, centerY + 20.0f}, it->label, style,
                                         TextAlign::Right);
                right -= width + 44.0f;
            }
        }

        // Soft dark bands at the top and bottom keep the text readable over any part of the world.
        void DrawShade(Painter& painter)
        {
            const Canvas& canvas = painter.GetCanvas();
            painter.FillVerticalGradient({0.0f, 0.0f, canvas.Width(), 340.0f}, kShade.WithAlpha(130), kShade.WithAlpha(0));
            painter.FillVerticalGradient({0.0f, canvas.Height() - 280.0f, canvas.Width(), canvas.Height()},
                                         kShade.WithAlpha(0), kShade.WithAlpha(150));
        }

        void DrawLogo(Painter& painter)
        {
            // Placeholder until the real SA logo artwork.
            painter.DrawString({kMargin, kMargin}, "GRAND THEFT AUTO", {fonts::Heading(), 40.0f, kWhite, 0.12f});
            painter.DrawString({kMargin, kMargin + 52.0f}, "SAN ANDREAS", {fonts::HeadingBold(), 120.0f, kWhite, 0.02f});
        }

        // One tab label, right-aligned at `right`, underlined when active. Returns its width.
        float DrawTab(Painter& painter, float right, float centerY, const char* label, bool active)
        {
            const TextStyle style = TabStyle(active);
            const float width = painter.MeasureString(label, style);
            const Rect box{right - width, centerY - 24.0f, right, centerY + 24.0f};
            painter.DrawStringInRect(box, label, style, TextAlign::Right);
            if (active)
            {
                painter.FillRect({box.left, box.bottom + 8.0f, box.right, box.bottom + 12.0f}, kWhite);
            }
            return width;
        }

        void DrawTabs(Painter& painter)
        {
            // Left to right: [Q] STORY  EXTRAS [E]
            const float centerY = kMargin + kKeyHeight * 0.5f;
            float right = painter.GetCanvas().Width() - kMargin;

            right -= DrawKey(painter, right, centerY, "E") + 18.0f;
            right -= DrawTab(painter, right, centerY, "EXTRAS", gTab == Tab::Extras) + 36.0f;
            right -= DrawTab(painter, right, centerY, "STORY", gTab == Tab::Story) + 18.0f;
            DrawKey(painter, right, centerY, "Q");
        }

        void DrawStoryList(Painter& painter)
        {
            const Canvas& canvas = painter.GetCanvas();
            constexpr float kRowHeight = 72.0f;
            constexpr float kRowWidth = 560.0f;
            constexpr float kTextInset = 24.0f;

            float top = canvas.Height() * 0.5f - kRowHeight;
            for (int i = 0; i < static_cast<int>(kStoryItems.size()); ++i)
            {
                const bool selected = i == gStoryItem;
                const Rect row = Rect::FromSize(kMargin - kTextInset, top, kRowWidth, kRowHeight);
                if (selected)
                {
                    // Fades out to the right, so the highlight has no hard right edge.
                    painter.FillHorizontalGradient(row, kHighlight, kHighlight.WithAlpha(0));
                    painter.FillRect({row.left, row.top, row.left + 4.0f, row.bottom}, kWhite);
                }
                painter.DrawStringInRect({row.left + kTextInset, row.top, row.right, row.bottom}, kStoryItems[i],
                                         {fonts::TextMedium(), 44.0f, selected ? kWhite : kDimmed, 0.0f},
                                         TextAlign::Left);
                top += kRowHeight + 8.0f;
            }
        }

        void Draw()
        {
            if (!panorama::IsActive())
            {
                return;
            }

            const Canvas canvas(SCREEN_WIDTH, SCREEN_HEIGHT);
            Painter painter(canvas);

            DrawShade(painter);
            DrawLogo(painter);
            DrawTabs(painter);

            if (gScreen == Screen::Main)
            {
                static constexpr std::array<Prompt, 3> prompts{{
                    {"SETTINGS", "Z"},
                    {"STORY", "ENTER"},
                    {"QUIT GAME", "BACKSPACE"},
                }};
                DrawPrompts(painter, prompts);
            }
            else
            {
                DrawStoryList(painter);
                static const std::array<Prompt, 3> prompts{{
                    {"NAVIGATE", kArrowUp, kArrowDown},
                    {"SELECT", "ENTER"},
                    {"BACK", "BACKSPACE"},
                }};
                DrawPrompts(painter, prompts);
            }
        }

        // --- Input ------------------------------------------------------------------------------

        // True on the frame a key goes down. GetAsyncKeyState reads the keyboard directly; the game's own
        // input is disabled for the hidden player.
        bool JustPressed(int key)
        {
            static std::array<bool, 256> wasDown{};
            const bool isDown = (GetAsyncKeyState(key) & 0x8000) != 0;
            const bool pressed = isDown && !wasDown[key];
            wasDown[key] = isDown;
            return pressed;
        }

        void OpenScreen(Screen screen)
        {
            gScreen = screen;
            panorama::FlyTo(screen == Screen::Story ? kStoryView : panorama::kOpeningView, kFlightMs);
        }

        void HandleInput()
        {
            // The stock pause menu can still be opened with Esc; its keys are not ours.
            if (!panorama::IsActive() || FrontEndMenuManager.m_bMenuActive)
            {
                return;
            }

            // Read every key each frame so the "was down" state stays current.
            const bool enter = JustPressed(VK_RETURN);
            const bool back = JustPressed(VK_BACK);
            const bool up = JustPressed(VK_UP);
            const bool down = JustPressed(VK_DOWN);
            const bool settings = JustPressed('Z');
            const bool previousTab = JustPressed('Q');
            const bool nextTab = JustPressed('E');

            if (previousTab)
            {
                gTab = Tab::Story;
            }
            if (nextTab)
            {
                gTab = Tab::Extras;
            }

            if (gScreen == Screen::Main)
            {
                if (enter)
                {
                    OpenScreen(Screen::Story);
                }
                else if (settings)
                {
                    log::Info("Start screen: Settings (not wired yet)");
                }
                else if (back)
                {
                    log::Info("Start screen: Quit Game (not wired yet)");
                }
                return;
            }

            const int count = static_cast<int>(kStoryItems.size());
            if (up)
            {
                gStoryItem = (gStoryItem + count - 1) % count;
            }
            if (down)
            {
                gStoryItem = (gStoryItem + 1) % count;
            }
            if (enter)
            {
                log::Info("Start screen: {} (not wired yet)", kStoryItems[gStoryItem]);
            }
            if (back)
            {
                OpenScreen(Screen::Main);
            }
        }
    }

    void Install()
    {
        plugin::Events::drawingEvent += [] { Draw(); };
        plugin::Events::gameProcessEvent += [] { HandleInput(); };
    }
}
