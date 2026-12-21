#include "games/sa/StartScreen.h"

#include <plugin.h>
#include <CFont.h>
#include <CMenuManager.h>
#include <CRGBA.h>
#include <extensions/Screen.h>

#include <array>
#include <span>

#include "core/Log.h"
#include "core/render/Canvas.h"
#include "core/render/Color.h"
#include "core/render/Painter.h"
#include "games/sa/Panorama.h"

namespace parallax::sa::start_screen
{
    namespace
    {
        using render::Canvas;
        using render::Color;
        using render::Painter;
        using render::Rect;

        // Distance from the screen edges, in virtual units.
        constexpr float kMargin = 96.0f;
        constexpr float kKeyHeight = 34.0f;

        constexpr float kFlightMs = 2500.0f;

        // Prototype shot for the Story screen: Downtown from the south-west.
        const panorama::Viewpoint kStoryView{{1300.0f, -1520.0f, 95.0f}, {1560.0f, -1300.0f, 70.0f}};

        constexpr Color kWhite = render::colors::kWhite;
        constexpr Color kDimmed = kWhite.WithAlpha(140);
        constexpr Color kShadow = render::colors::kBlack.WithAlpha(200);
        constexpr Color kKeyBox = kWhite.WithAlpha(230);
        constexpr Color kKeyText = Color::FromHex(0x141414);
        constexpr Color kHighlight = kWhite.WithAlpha(60);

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

        struct Prompt
        {
            const char* label;
            const char* key;
        };

        Screen gScreen = Screen::Main;
        Tab gTab = Tab::Story;
        int gStoryItem = 0;

        constexpr std::array kStoryItems{"Continue", "Load Game", "New Game"};

        // --- Text -------------------------------------------------------------------------------
        // The game's CFont until the custom font arrives (#27). Positions and sizes go through the
        // canvas, so text scales the same way as the shapes.

        CRGBA ToGame(Color color)
        {
            return CRGBA(color.r, color.g, color.b, color.a);
        }

        // CFont scales are relative to the game's original 640x448 layout; at 1920x1080 a scale of 1
        // is 1.5 pixels wide and 1080/448 pixels tall per font unit.
        void SetText(const Canvas& canvas, eFontStyle style, float scale, Color color)
        {
            constexpr float kWidthPerUnit = 1920.0f / 640.0f * 0.5f;
            constexpr float kHeightPerUnit = 1080.0f / 448.0f;

            CFont::SetFontStyle(style);
            CFont::SetScale(canvas.ToScreen(scale * kWidthPerUnit), canvas.ToScreen(scale * kHeightPerUnit));
            CFont::SetColor(ToGame(color));
            CFont::SetOrientation(ALIGN_LEFT);
            CFont::SetProportional(true);
            CFont::SetBackground(false, false);
            CFont::SetWrapx(SCREEN_WIDTH);
            CFont::SetRightJustifyWrap(0.0f);
            CFont::SetDropColor(ToGame(kShadow));
            CFont::SetDropShadowPosition(1);
            CFont::SetEdge(0);
        }

        // Width of a string in virtual units, with the current text settings.
        float TextWidth(const Canvas& canvas, const char* text)
        {
            return canvas.FromScreen(CFont::GetStringWidth(text, true));
        }

        void Print(const Canvas& canvas, float x, float y, const char* text)
        {
            const render::Vec2 position = canvas.ToScreen(render::Vec2{x, y});
            CFont::PrintString(position.x, position.y, text);
        }

        // --- Elements ---------------------------------------------------------------------------

        // A key in a rounded box, e.g. [Enter], with its right edge at `right`. Returns the box width.
        float DrawKey(Painter& painter, float right, float top, const char* key)
        {
            const Canvas& canvas = painter.GetCanvas();
            SetText(canvas, FONT_SUBTITLES, 0.45f, kKeyText);
            CFont::SetDropShadowPosition(0);

            const float padding = 8.0f;
            const float width = TextWidth(canvas, key) + padding * 2.0f;
            painter.FillRoundedRect({right - width, top, right, top + kKeyHeight}, 6.0f, kKeyBox);
            Print(canvas, right - width + padding, top + 4.0f, key);
            return width;
        }

        // Prompts in a row, right-aligned at the bottom right: "Label [Key]  Label [Key] ...".
        void DrawPrompts(Painter& painter, std::span<const Prompt> prompts)
        {
            const Canvas& canvas = painter.GetCanvas();
            float right = canvas.Width() - kMargin;
            const float top = canvas.Height() - kMargin - kKeyHeight;

            for (auto it = prompts.rbegin(); it != prompts.rend(); ++it)
            {
                right -= DrawKey(painter, right, top, it->key) + 10.0f;

                SetText(canvas, FONT_MENU, 0.55f, kWhite);
                const float width = TextWidth(canvas, it->label);
                Print(canvas, right - width, top + 2.0f, it->label);
                right -= width + 40.0f;
            }
        }

        void DrawLogo(const Canvas& canvas)
        {
            // Placeholder until the real SA logo artwork.
            SetText(canvas, FONT_PRICEDOWN, 1.1f, kWhite);
            Print(canvas, kMargin, kMargin, "Grand Theft Auto");
            SetText(canvas, FONT_PRICEDOWN, 2.2f, kWhite);
            Print(canvas, kMargin, kMargin + 60.0f, "San Andreas");
        }

        // One tab label, right-aligned at `right`, underlined when active. Returns its width.
        float DrawTab(Painter& painter, float right, float top, const char* label, bool active)
        {
            const Canvas& canvas = painter.GetCanvas();
            SetText(canvas, FONT_MENU, 0.6f, active ? kWhite : kDimmed);
            const float width = TextWidth(canvas, label);
            Print(canvas, right - width, top, label);
            if (active)
            {
                painter.FillRect({right - width, top + 40.0f, right, top + 44.0f}, kWhite);
            }
            return width;
        }

        void DrawTabs(Painter& painter)
        {
            // Right to left: [Q] Story Extras [E]
            const float top = kMargin;
            float right = painter.GetCanvas().Width() - kMargin;

            right -= DrawKey(painter, right, top, "E") + 14.0f;
            right -= DrawTab(painter, right, top, "Extras", gTab == Tab::Extras) + 30.0f;
            right -= DrawTab(painter, right, top, "Story", gTab == Tab::Story) + 14.0f;
            DrawKey(painter, right, top, "Q");
        }

        void DrawStoryList(Painter& painter)
        {
            const Canvas& canvas = painter.GetCanvas();
            const float left = kMargin;
            float top = canvas.Height() * 0.5f;
            for (int i = 0; i < static_cast<int>(kStoryItems.size()); ++i)
            {
                const bool selected = i == gStoryItem;
                if (selected)
                {
                    // Fades out to the right, so the highlight has no hard right edge.
                    painter.FillHorizontalGradient({left - 16.0f, top - 6.0f, left + 420.0f, top + 50.0f}, kHighlight,
                                                   kHighlight.WithAlpha(0));
                }
                SetText(canvas, FONT_MENU, 0.8f, selected ? kWhite : kDimmed);
                Print(canvas, left, top, kStoryItems[i]);
                top += 64.0f;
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

            DrawLogo(canvas);
            DrawTabs(painter);

            if (gScreen == Screen::Main)
            {
                static constexpr std::array<Prompt, 3> prompts{{{"Settings", "Z"}, {"Story", "Enter"}, {"Quit Game", "Backspace"}}};
                DrawPrompts(painter, prompts);
            }
            else
            {
                DrawStoryList(painter);
                static constexpr std::array<Prompt, 2> prompts{{{"Select", "Enter"}, {"Back", "Backspace"}}};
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
