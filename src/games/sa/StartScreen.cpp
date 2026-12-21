#include "games/sa/StartScreen.h"

#include <plugin.h>
#include <CCamera.h>
#include <CMenuManager.h>
#include <extensions/Screen.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <optional>
#include <span>

#include "core/Log.h"
#include "core/render/Canvas.h"
#include "core/render/Color.h"
#include "core/render/Font.h"
#include "core/render/Painter.h"
#include "games/sa/Fonts.h"
#include "games/sa/GameStart.h"
#include "games/sa/Panorama.h"
#include "games/sa/StartupLoad.h"

namespace parallax::sa::start_screen
{
    namespace
    {
        using Clock = std::chrono::steady_clock;
        using render::Canvas;
        using render::Color;
        using render::Painter;
        using render::Rect;
        using render::TextAlign;
        using render::TextStyle;

        // Distance from the screen edges, in virtual units.
        constexpr float kMargin = 96.0f;

        constexpr float kFlightMs = 2500.0f;

        // A new row of prompts fades in over this time, so the swap isn't abrupt.
        constexpr float kRowFadeInMs = 200.0f;
        // Before a new world loads, the panorama and the screen fade to black over this time.
        constexpr float kLeaveFadeSeconds = 0.6f;
        constexpr short kFadeToBlack = 0; // CCamera::Fade direction
        constexpr short kFadeToPicture = 1;

        // Prototype shot for the Story screen: Downtown from the south-west.
        const panorama::Viewpoint kStoryView{{1300.0f, -1520.0f, 95.0f}, {1560.0f, -1300.0f, 70.0f}};

        constexpr Color kWhite = render::colors::kWhite;
        constexpr Color kDimmed = kWhite.WithAlpha(140);
        constexpr Color kShade = render::colors::kBlack;
        constexpr Color kKeyFace = kWhite;
        constexpr Color kKeyRingColor = Color::FromHex(0x1C181E).WithAlpha(230);
        constexpr Color kKeyLabel = Color::FromHex(0x18141A);

        // Key caps: a white rounded box with a dark ring and the key's name, as GTA draws them.
        constexpr float kKeyHeight = 40.0f;
        constexpr float kKeyRadius = 7.0f;
        constexpr float kKeyRingWidth = 2.0f;
        constexpr float kKeyPadding = 12.0f;

        enum class Screen
        {
            Main,
            Story,
            QuitConfirm,
        };

        enum class Tab
        {
            Story,
            Extras,
        };

        // What happens once the screen has faded out.
        enum class Exit
        {
            None,
            Continue,
            NewGame,
        };

        // A prompt such as "SELECT [ENTER]". Without a key it is a plain label, such as a question.
        struct Prompt
        {
            const char* label;
            const char* key = nullptr;
        };

        Screen gScreen = Screen::Main;
        Tab gTab = Tab::Story;
        Clock::time_point gScreenShownAt;
        Exit gExit = Exit::None;
        bool gExitDone = false;
        Clock::time_point gExitStartedAt;

        float MillisecondsSince(Clock::time_point time)
        {
            return std::chrono::duration<float, std::milli>(Clock::now() - time).count();
        }

        bool HasSave()
        {
            return startup::MostRecentSaveSlot().has_value();
        }

        // --- Text styles ------------------------------------------------------------------------

        TextStyle KeyLabelStyle(float opacity)
        {
            return {fonts::HeadingBold(), 26.0f, kKeyLabel.Faded(opacity), 0.02f};
        }

        TextStyle PromptStyle(float opacity)
        {
            return {fonts::Heading(), 30.0f, kWhite.Faded(opacity), 0.04f};
        }

        TextStyle TabStyle(bool active, float opacity)
        {
            return {fonts::Heading(), 36.0f, (active ? kWhite : kDimmed).Faded(opacity), 0.04f};
        }

        // --- Elements ---------------------------------------------------------------------------

        // A key cap with its right edge at `right` and its vertical center at `centerY`. Returns its width.
        float DrawKey(Painter& painter, float right, float centerY, const char* key, float opacity)
        {
            const TextStyle style = KeyLabelStyle(opacity);
            const float width = std::max(kKeyHeight, painter.MeasureString(key, style) + kKeyPadding * 2.0f);
            const Rect box{right - width, centerY - kKeyHeight * 0.5f, right, centerY + kKeyHeight * 0.5f};
            painter.FillRoundedRect(box, kKeyRadius, kKeyRingColor.Faded(opacity));
            painter.FillRoundedRect(box.Inset(kKeyRingWidth), kKeyRadius - kKeyRingWidth, kKeyFace.Faded(opacity));
            painter.DrawStringInRect(box, key, style);
            return width;
        }

        // Prompts in a row, right-aligned at the bottom right: "LABEL [KEY]   LABEL [KEY] ...".
        // Every screen puts its row in this same place.
        void DrawPrompts(Painter& painter, std::span<const Prompt> prompts, float opacity)
        {
            const Canvas& canvas = painter.GetCanvas();
            const TextStyle style = PromptStyle(opacity);
            const float centerY = canvas.Height() - kMargin - kKeyHeight * 0.5f;
            float right = canvas.Width() - kMargin;

            for (auto it = prompts.rbegin(); it != prompts.rend(); ++it)
            {
                if (it->key)
                {
                    right -= DrawKey(painter, right, centerY, it->key, opacity) + 12.0f;
                }
                const float width = painter.MeasureString(it->label, style);
                painter.DrawStringInRect({right - width, centerY - 20.0f, right, centerY + 20.0f}, it->label, style,
                                         TextAlign::Right);
                right -= width + 44.0f;
            }
        }

        // Soft dark bands at the top and bottom keep the text readable over any part of the world.
        void DrawShade(Painter& painter, float opacity)
        {
            const Canvas& canvas = painter.GetCanvas();
            const Color top = kShade.WithAlpha(130).Faded(opacity);
            const Color bottom = kShade.WithAlpha(150).Faded(opacity);
            painter.FillVerticalGradient({0.0f, 0.0f, canvas.Width(), 340.0f}, top, top.WithAlpha(0));
            painter.FillVerticalGradient({0.0f, canvas.Height() - 280.0f, canvas.Width(), canvas.Height()},
                                         bottom.WithAlpha(0), bottom);
        }

        void DrawLogo(Painter& painter, float opacity)
        {
            // Placeholder until the real SA logo artwork.
            painter.DrawString({kMargin, kMargin}, "GRAND THEFT AUTO",
                               {fonts::Heading(), 40.0f, kWhite.Faded(opacity), 0.12f});
            painter.DrawString({kMargin, kMargin + 52.0f}, "SAN ANDREAS",
                               {fonts::HeadingBold(), 120.0f, kWhite.Faded(opacity), 0.02f});
        }

        // One tab label, right-aligned at `right`, underlined when active. Returns its width.
        float DrawTab(Painter& painter, float right, float centerY, const char* label, bool active, float opacity)
        {
            const TextStyle style = TabStyle(active, opacity);
            const float width = painter.MeasureString(label, style);
            const Rect box{right - width, centerY - 24.0f, right, centerY + 24.0f};
            painter.DrawStringInRect(box, label, style, TextAlign::Right);
            if (active)
            {
                painter.FillRect({box.left, box.bottom + 8.0f, box.right, box.bottom + 12.0f}, kWhite.Faded(opacity));
            }
            return width;
        }

        void DrawTabs(Painter& painter, float opacity)
        {
            // Left to right: [Q] STORY  EXTRAS [E]
            const float centerY = kMargin + kKeyHeight * 0.5f;
            float right = painter.GetCanvas().Width() - kMargin;

            right -= DrawKey(painter, right, centerY, "E", opacity) + 18.0f;
            right -= DrawTab(painter, right, centerY, "EXTRAS", gTab == Tab::Extras, opacity) + 36.0f;
            right -= DrawTab(painter, right, centerY, "STORY", gTab == Tab::Story, opacity) + 18.0f;
            DrawKey(painter, right, centerY, "Q", opacity);
        }

        // The prompts of the current screen.
        std::span<const Prompt> CurrentPrompts()
        {
            static constexpr std::array<Prompt, 3> kMain{{
                {"SETTINGS", "Z"},
                {"STORY", "ENTER"},
                {"QUIT GAME", "BACKSPACE"},
            }};
            static constexpr std::array<Prompt, 4> kStory{{
                {"CONTINUE", "ENTER"},
                {"LOAD GAME", "L"},
                {"NEW GAME", "N"},
                {"BACK", "BACKSPACE"},
            }};
            // Without a save there is nothing to continue, so Enter starts a new game.
            static constexpr std::array<Prompt, 3> kStoryWithoutSave{{
                {"NEW GAME", "ENTER"},
                {"LOAD GAME", "L"},
                {"BACK", "BACKSPACE"},
            }};
            static constexpr std::array<Prompt, 3> kQuitConfirm{{
                {"QUIT TO DESKTOP?"},
                {"YES", "ENTER"},
                {"NO", "BACKSPACE"},
            }};

            switch (gScreen)
            {
            case Screen::Main:
                return kMain;
            case Screen::Story:
                if (HasSave())
                {
                    return kStory;
                }
                return kStoryWithoutSave;
            case Screen::QuitConfirm:
                return kQuitConfirm;
            }
            return kMain;
        }

        void Draw()
        {
            if (!panorama::IsActive())
            {
                return;
            }

            // Everything fades out together while the screen is leaving for a new world.
            const float opacity =
                gExit == Exit::None ? 1.0f : 1.0f - MillisecondsSince(gExitStartedAt) / (kLeaveFadeSeconds * 1000.0f);
            if (opacity <= 0.0f)
            {
                return;
            }
            const float rowOpacity = opacity * std::min(1.0f, MillisecondsSince(gScreenShownAt) / kRowFadeInMs);

            const Canvas canvas(SCREEN_WIDTH, SCREEN_HEIGHT);
            Painter painter(canvas);

            DrawShade(painter, opacity);
            DrawLogo(painter, opacity);
            DrawTabs(painter, opacity);
            DrawPrompts(painter, CurrentPrompts(), rowOpacity);
        }

        // --- Actions ----------------------------------------------------------------------------

        void OpenScreen(Screen screen)
        {
            const Screen previous = gScreen;
            gScreen = screen;
            gScreenShownAt = Clock::now();

            // The camera moves between the main and the Story views; the quit question stays on the main view.
            if (screen == Screen::Story && previous == Screen::Main)
            {
                panorama::FlyTo(kStoryView, kFlightMs);
            }
            else if (screen == Screen::Main && previous == Screen::Story)
            {
                panorama::FlyTo(panorama::kOpeningView, kFlightMs);
            }
        }

        // Fades the panorama to black; the new world starts loading once the fade has finished.
        void Leave(Exit exit)
        {
            gExit = exit;
            gExitDone = false;
            gExitStartedAt = Clock::now();
            TheCamera.Fade(kLeaveFadeSeconds, kFadeToBlack);
        }

        // Runs once the fade-out has finished.
        void FinishLeaving()
        {
            const Exit exit = gExit;
            if (exit == Exit::Continue)
            {
                const std::optional<int> slot = startup::MostRecentSaveSlot();
                if (slot && game_start::LoadSave(*slot))
                {
                    return;
                }
                // The save is gone or damaged: come back to the start screen.
                log::Warning("Continue failed: back to the start screen");
                gExit = Exit::None;
                TheCamera.Fade(kLeaveFadeSeconds, kFadeToPicture);
                return;
            }
            if (exit == Exit::NewGame)
            {
                game_start::StartNewGame();
            }
        }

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
            const bool settings = JustPressed('Z');
            const bool load = JustPressed('L');
            const bool newGame = JustPressed('N');
            const bool previousTab = JustPressed('Q');
            const bool nextTab = JustPressed('E');

            if (gExit != Exit::None)
            {
                // Leaving: input is ignored until the fade has finished and the new world takes over.
                if (!gExitDone && MillisecondsSince(gExitStartedAt) >= kLeaveFadeSeconds * 1000.0f)
                {
                    gExitDone = true;
                    FinishLeaving();
                }
                return;
            }

            if (previousTab)
            {
                gTab = Tab::Story;
            }
            if (nextTab)
            {
                gTab = Tab::Extras;
            }

            switch (gScreen)
            {
            case Screen::Main:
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
                    OpenScreen(Screen::QuitConfirm);
                }
                break;

            case Screen::Story:
                if (enter)
                {
                    Leave(HasSave() ? Exit::Continue : Exit::NewGame);
                }
                else if (newGame && HasSave())
                {
                    Leave(Exit::NewGame);
                }
                else if (load)
                {
                    log::Info("Start screen: Load Game (not wired yet)");
                }
                else if (back)
                {
                    OpenScreen(Screen::Main);
                }
                break;

            case Screen::QuitConfirm:
                if (enter)
                {
                    game_start::QuitToDesktop();
                }
                else if (back)
                {
                    OpenScreen(Screen::Main);
                }
                break;
            }
        }
    }

    void Install()
    {
        plugin::Events::drawingEvent += [] { Draw(); };
        plugin::Events::gameProcessEvent += [] { HandleInput(); };
    }
}
