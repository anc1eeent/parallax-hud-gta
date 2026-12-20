#include "games/sa/StartScreen.h"

#include <plugin.h>
#include <CFont.h>
#include <CMenuManager.h>
#include <CRect.h>
#include <CRGBA.h>
#include <CSprite2d.h>
#include <extensions/Screen.h>

#include <array>
#include <span>

#include "core/Log.h"
#include "games/sa/Panorama.h"

namespace parallax::sa::start_screen
{
    namespace
    {
        // Layout is in virtual 1920x1080 units, converted to the real resolution when drawing.
        constexpr float kVirtualWidth = 1920.0f;
        constexpr float kVirtualHeight = 1080.0f;
        constexpr float kMargin = 96.0f;

        constexpr float kFlightMs = 2500.0f;

        // Prototype shot for the Story screen: Downtown from the south-west.
        const panorama::Viewpoint kStoryView{{1300.0f, -1520.0f, 95.0f}, {1560.0f, -1300.0f, 70.0f}};

        const CRGBA kWhite{255, 255, 255, 255};
        const CRGBA kDimmed{255, 255, 255, 140};
        const CRGBA kShadow{0, 0, 0, 200};
        const CRGBA kKeyBox{255, 255, 255, 230};
        const CRGBA kKeyText{20, 20, 20, 255};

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

        // --- Drawing helpers --------------------------------------------------------------------

        float X(float virtualX)
        {
            return virtualX * SCREEN_WIDTH / kVirtualWidth;
        }

        float Y(float virtualY)
        {
            return virtualY * SCREEN_HEIGHT / kVirtualHeight;
        }

        void FillRect(float left, float top, float right, float bottom, const CRGBA& color)
        {
            CSprite2d::DrawRect(CRect(X(left), Y(top), X(right), Y(bottom)), color);
        }

        // CFont sizes are relative to the game's original 640x448 layout.
        void SetText(eFontStyle style, float scale, const CRGBA& color, eFontAlignment alignment)
        {
            CFont::SetFontStyle(style);
            CFont::SetScale(scale * SCREEN_WIDTH / 640.0f * 0.5f, scale * SCREEN_HEIGHT / 448.0f);
            CFont::SetColor(color);
            CFont::SetOrientation(alignment);
            CFont::SetProportional(true);
            CFont::SetBackground(false, false);
            CFont::SetWrapx(SCREEN_WIDTH);
            CFont::SetRightJustifyWrap(0.0f);
            CFont::SetDropColor(kShadow);
            CFont::SetDropShadowPosition(1);
            CFont::SetEdge(0);
        }

        // Width of a string in virtual units, with the current text settings.
        float TextWidth(const char* text)
        {
            return CFont::GetStringWidth(text, true) * kVirtualWidth / SCREEN_WIDTH;
        }

        void Print(float x, float y, const char* text)
        {
            CFont::PrintString(X(x), Y(y), text);
        }

        // A key in a filled box, e.g. [Enter]. Returns the box width.
        float DrawKey(float right, float top, const char* key)
        {
            SetText(FONT_SUBTITLES, 0.45f, kKeyText, ALIGN_LEFT);
            CFont::SetDropShadowPosition(0);
            const float padding = 8.0f;
            const float width = TextWidth(key) + padding * 2.0f;
            FillRect(right - width, top, right, top + 34.0f, kKeyBox);
            Print(right - width + padding, top + 4.0f, key);
            return width;
        }

        // Prompts in a row, right-aligned at the bottom right: "Label [Key]  Label [Key] ...".
        void DrawPrompts(std::span<const Prompt> prompts)
        {
            float right = kVirtualWidth - kMargin;
            const float top = kVirtualHeight - kMargin - 34.0f;

            for (auto it = prompts.rbegin(); it != prompts.rend(); ++it)
            {
                right -= DrawKey(right, top, it->key) + 10.0f;

                SetText(FONT_MENU, 0.55f, kWhite, ALIGN_LEFT);
                const float width = TextWidth(it->label);
                Print(right - width, top + 2.0f, it->label);
                right -= width + 40.0f;
            }
        }

        void DrawLogo()
        {
            // Placeholder until the real SA logo artwork.
            SetText(FONT_PRICEDOWN, 1.1f, kWhite, ALIGN_LEFT);
            Print(kMargin, kMargin, "Grand Theft Auto");
            SetText(FONT_PRICEDOWN, 2.2f, kWhite, ALIGN_LEFT);
            Print(kMargin, kMargin + 60.0f, "San Andreas");
        }

        void DrawTabs()
        {
            // Right to left: [E] Extras Story [Q]
            const float top = kMargin;
            float right = kVirtualWidth - kMargin;

            right -= DrawKey(right, top, "E") + 14.0f;

            SetText(FONT_MENU, 0.6f, gTab == Tab::Extras ? kWhite : kDimmed, ALIGN_LEFT);
            float width = TextWidth("Extras");
            Print(right - width, top, "Extras");
            if (gTab == Tab::Extras)
            {
                FillRect(right - width, top + 40.0f, right, top + 44.0f, kWhite);
            }
            right -= width + 30.0f;

            SetText(FONT_MENU, 0.6f, gTab == Tab::Story ? kWhite : kDimmed, ALIGN_LEFT);
            width = TextWidth("Story");
            Print(right - width, top, "Story");
            if (gTab == Tab::Story)
            {
                FillRect(right - width, top + 40.0f, right, top + 44.0f, kWhite);
            }
            right -= width + 14.0f;

            DrawKey(right, top, "Q");
        }

        void DrawStoryList()
        {
            const float left = kMargin;
            float top = kVirtualHeight * 0.5f;
            for (int i = 0; i < static_cast<int>(kStoryItems.size()); ++i)
            {
                const bool selected = i == gStoryItem;
                if (selected)
                {
                    FillRect(left - 16.0f, top - 6.0f, left + 420.0f, top + 50.0f, CRGBA(255, 255, 255, 60));
                }
                SetText(FONT_MENU, 0.8f, selected ? kWhite : kDimmed, ALIGN_LEFT);
                Print(left, top, kStoryItems[i]);
                top += 64.0f;
            }
        }

        void Draw()
        {
            if (!panorama::IsActive())
            {
                return;
            }

            DrawLogo();
            DrawTabs();

            if (gScreen == Screen::Main)
            {
                static constexpr std::array<Prompt, 3> prompts{{{"Settings", "Z"}, {"Story", "Enter"}, {"Quit Game", "Backspace"}}};
                DrawPrompts(prompts);
            }
            else
            {
                DrawStoryList();
                static constexpr std::array<Prompt, 2> prompts{{{"Select", "Enter"}, {"Back", "Backspace"}}};
                DrawPrompts(prompts);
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
