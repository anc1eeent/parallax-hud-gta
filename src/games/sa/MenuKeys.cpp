#include "games/sa/MenuKeys.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX

#include <plugin.h>
#include <CControllerConfigManager.h>
#include <CMenuManager.h>
#include <CPad.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <optional>

#include "core/Input.h"
#include "core/Log.h"
#include "core/Module.h"
#include "games/sa/ModSettings.h"
#include "games/sa/TestGamepad.h"

namespace parallax::sa::menu_keys
{
    namespace
    {
        using gamepad::Button;
        using gamepad::Reading;
        using Clock = std::chrono::steady_clock;

        // The number of the maker of the game's first joystick (CJoySticks::JoyStickNum[0].wVendorID).
        constexpr std::uintptr_t kJoystickVendor = 0xC9214C;
        constexpr DWORD kSony = 0x054C;
        // Where RenderWare's skeleton keeps the window, Direct3D and DirectInput (psGlobalType). The first joystick is a
        // pointer in it, null without one.
        constexpr std::uintptr_t kPlatformGlobals = 0xC17054;
        constexpr std::uintptr_t kFirstJoystick = 0x20;

        struct State
        {
            bool byGamepad = false;
            bool hadKeys = false; // in the frame before
            Kind kind = Kind::None;
            float scroll = 0.0f;
            Clock::time_point updatedAt;
        };

        // A function-local static, constructed on first use (see Log.cpp for why).
        State& Current()
        {
            static State state;
            return state;
        }

        // --- Gamepads that aren't of the Xbox kind ---------------------------------------------------------

        bool GameHasJoystick()
        {
            const auto globals = *reinterpret_cast<const std::uintptr_t*>(kPlatformGlobals);
            return globals != 0 && *reinterpret_cast<void* const*>(globals + kFirstJoystick) != nullptr;
        }

        // Without a middle to rest in, a joystick of the game has nothing to take away: the game leaves out small
        // movements itself.
        float FromGame(short value)
        {
            return std::clamp(static_cast<float>(value) / 128.0f, -1.0f, 1.0f);
        }

        // DualShock 4 and DualSense number their buttons in the same way. The game would take them for those of an older
        // gamepad and call Square Circle. The sticks come from the game, and `hasKeys` means that they are the keyboard's.
        Reading ReadSony(bool hasKeys)
        {
            const DIJOYSTATE2& state = ControlsManager.m_currPadState;
            constexpr std::array kOrder{Button::X,  Button::A,  Button::B,    Button::Y,     Button::LB, Button::RB,
                                        Button::LT, Button::RT, Button::Back, Button::Start, Button::LS, Button::RS};
            Reading reading;
            for (std::size_t i = 0; i < kOrder.size(); ++i)
            {
                reading[kOrder[i]] = (state.rgbButtons[i] & 0x80) != 0;
            }
            const DWORD hat = state.rgdwPOV[0]; // hundredths of a degree, clockwise from the top
            if (LOWORD(hat) != 0xFFFF)
            {
                reading[Button::Up] = hat >= 31500 || hat <= 4500;
                reading[Button::Right] = hat >= 4500 && hat <= 13500;
                reading[Button::Down] = hat >= 13500 && hat <= 22500;
                reading[Button::Left] = hat >= 22500 && hat <= 31500;
            }
            if (hasKeys)
            {
                return reading;
            }
            const CControllerState& game = CPad::GetPad(0)->NewState;
            const bool onStick = LOWORD(hat) == 0xFFFF; // the game mixes the D-pad into the stick
            reading.leftX = onStick ? FromGame(game.LeftStickX) : 0.0f;
            reading.leftY = onStick ? -FromGame(game.LeftStickY) : 0.0f;
            reading.rightX = FromGame(game.RightStickX);
            reading.rightY = -FromGame(game.RightStickY);
            return reading;
        }

        // What the game has understood. GInput writes its gamepads in there too.
        Reading ReadGame()
        {
            const CControllerState& state = CPad::GetPad(0)->NewState;
            Reading reading;
            reading[Button::A] = state.ButtonCross != 0;
            reading[Button::B] = state.ButtonCircle != 0;
            reading[Button::X] = state.ButtonSquare != 0;
            reading[Button::Y] = state.ButtonTriangle != 0;
            reading[Button::LB] = state.LeftShoulder1 != 0;
            reading[Button::RB] = state.RightShoulder1 != 0;
            reading[Button::LT] = state.LeftShoulder2 != 0;
            reading[Button::RT] = state.RightShoulder2 != 0;
            reading[Button::Back] = state.Select != 0;
            reading[Button::Start] = state.Start != 0;
            reading[Button::LS] = state.ShockButtonL != 0;
            reading[Button::RS] = state.ShockButtonR != 0;
            reading[Button::Up] = state.DPadUp != 0;
            reading[Button::Down] = state.DPadDown != 0;
            reading[Button::Left] = state.DPadLeft != 0;
            reading[Button::Right] = state.DPadRight != 0;
            reading.leftX = FromGame(state.LeftStickX);
            reading.leftY = -FromGame(state.LeftStickY);
            reading.rightX = FromGame(state.RightStickX);
            reading.rightY = -FromGame(state.RightStickY);
            return reading;
        }

        std::filesystem::path GInputDirectory()
        {
            static const std::filesystem::path folder = DirectoryOf(L"GInputSA.asi");
            return folder;
        }

        std::optional<Reading> Read()
        {
            State& state = Current();
#if defined(DEBUG)
            if (std::optional<Reading> reading = test_gamepad::Read())
            {
                state.kind = Kind::XInput;
                state.byGamepad = true; // the prompts change at once, without a press
                return reading;
            }
#endif
            const bool hasGInput = !GInputDirectory().empty();
            if (std::optional<Reading> reading = gamepad::ReadXInput())
            {
                state.kind = hasGInput ? Kind::GInput : Kind::XInput;
                return reading;
            }
            // GInput only knows gamepads that XInput has. So without one of these and without a joystick there is nothing to
            // read, whether GInput is there or not: what the game has understood then comes from the keyboard.
            if (!GameHasJoystick())
            {
                state.kind = Kind::None;
                return std::nullopt;
            }
            // While no menu is open, the game takes the keys for a gamepad too: Space is Cross then, and W is the stick. So
            // a key that is held down leaves out what the game has understood. This runs before the game reads its keys, so
            // all of that is one frame old, and a key that was just let go counts too.
            const bool keysNow = input::AnythingDown() || input::Wheel() != 0.0f;
            const bool hasKeys = !FrontEndMenuManager.m_bMenuActive && (keysNow || state.hadKeys);
            state.hadKeys = keysNow;
            if (!hasGInput && *reinterpret_cast<const DWORD*>(kJoystickVendor) == kSony)
            {
                state.kind = Kind::Sony; // the buttons come right from the joystick, not from the game's own mapping
                return ReadSony(hasKeys);
            }
            state.kind = hasGInput ? Kind::GInput : Kind::Other;
            if (hasKeys)
            {
                return std::nullopt;
            }
            return ReadGame();
        }

        bool Either(int key, Button button)
        {
            return input::Pressed(key) || gamepad::Pressed(button);
        }

        bool Direction(int key, Button button, Button stick)
        {
            return input::PressedOrRepeated(key) || gamepad::PressedOrRepeated(button) || gamepad::PressedOrRepeated(stick);
        }
    }

    void Update()
    {
        input::Update();
        gamepad::Update(input::WindowFocused() ? Read() : std::nullopt);
        // Diagnostics for the pause menu: does the Start button reach the mod, and does the game see it too?
        if (gamepad::Pressed(Button::Start))
        {
            log::Info("Gamepad: Start pressed");
        }
        if (const auto* pad = CPad::GetPad(0); pad && pad->NewState.Start && !pad->OldState.Start)
        {
            log::Info("Game: Start pressed");
        }

        State& state = Current();
        if (gamepad::IsTouched())
        {
            state.byGamepad = true;
        }
        else if (input::AnythingDown() || input::Wheel() != 0.0f)
        {
            state.byGamepad = false;
        }

        constexpr float kNotchesPerSecond = 9.0f;
        const Clock::time_point now = Clock::now();
        const float seconds = std::min(std::chrono::duration<float>(now - state.updatedAt).count(), 0.1f);
        state.updatedAt = now;
        state.scroll = -gamepad::RightY() * kNotchesPerSecond * seconds;
    }

    bool Up()
    {
        return Direction(VK_UP, Button::Up, Button::StickUp);
    }

    bool Down()
    {
        return Direction(VK_DOWN, Button::Down, Button::StickDown);
    }

    bool Left()
    {
        return Direction(VK_LEFT, Button::Left, Button::StickLeft);
    }

    bool Right()
    {
        return Direction(VK_RIGHT, Button::Right, Button::StickRight);
    }

    bool Accept()
    {
        return Either(VK_RETURN, Button::A);
    }

    bool Back()
    {
        return input::Pressed(VK_ESCAPE) || Either(VK_BACK, Button::B);
    }

    bool Remove()
    {
        return Either(VK_DELETE, Button::X);
    }

    bool Extra()
    {
        return Either('R', Button::Y);
    }

    bool PreviousTab()
    {
        return Either('Q', Button::LB);
    }

    bool NextTab()
    {
        return Either('E', Button::RB);
    }

    bool Pause()
    {
        return gamepad::Pressed(Button::Start);
    }

    float Scroll()
    {
        constexpr float kPage = 5.0f;
        const float pages = (input::PressedOrRepeated(VK_NEXT) ? 1.0f : 0.0f) - (input::PressedOrRepeated(VK_PRIOR) ? 1.0f : 0.0f);
        return Current().scroll - input::Wheel() + pages * kPage;
    }

    bool ByGamepad()
    {
        return Current().byGamepad;
    }

    void UseKeyboard()
    {
        Current().byGamepad = false;
    }

    Kind GamepadKind()
    {
        return Current().kind;
    }

    Style ButtonStyle()
    {
        switch (mod_settings::ButtonIcons())
        {
        case mod_settings::Buttons::Xbox:
            return Style::Xbox;
        case mod_settings::Buttons::PlayStation:
            return Style::PlayStation;
        case mod_settings::Buttons::Automatic:
            break;
        }
        // Steam Input and DS4Windows hide what the gamepad really is, but GInput has a setting of its own for this.
        static const bool ginputSaysPlayStation = []
        {
            const std::filesystem::path folder = GInputDirectory();
            return !folder.empty() &&
                   GetPrivateProfileIntW(L"GInput", L"PlayStationButtons", 0, (folder / L"GInputSA.ini").c_str()) != 0;
        }();
        return Current().kind == Kind::Sony || ginputSaysPlayStation ? Style::PlayStation : Style::Xbox;
    }
}
