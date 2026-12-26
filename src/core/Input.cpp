#include "core/Input.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <array>
#include <chrono>

namespace parallax::input
{
    namespace
    {
        using Clock = std::chrono::steady_clock;

        // Auto-repeat timing, close to the Windows keyboard defaults.
        constexpr auto kRepeatDelay = std::chrono::milliseconds(400);
        constexpr auto kRepeatInterval = std::chrono::milliseconds(70);

        constexpr int kKeyCount = 256;

        struct State
        {
            std::array<bool, kKeyCount> down{};
            std::array<bool, kKeyCount> pressed{};
            std::array<bool, kKeyCount> repeated{};
            std::array<bool, kKeyCount> released{};
            std::array<Clock::time_point, kKeyCount> nextRepeat{};
            bool focused = false;
            HHOOK wheelHook = nullptr;
            int wheelUnits = 0; // since the last Update()
            float wheel = 0.0f;
        };

        // A function-local static, constructed on first use (see Log.cpp for why).
        State& Keys()
        {
            static State state;
            return state;
        }

        // The game's own record of the wheel can stay at its last value for many frames, for example when the player
        // sits at another computer and works over a remote desktop. Windows sends one message for one movement, so the
        // messages of the game's window are counted instead.
        LRESULT CALLBACK CountWheel(int code, WPARAM removed, LPARAM message)
        {
            const MSG& sent = *reinterpret_cast<const MSG*>(message);
            if (code == HC_ACTION && (removed & PM_REMOVE) != 0 && sent.message == WM_MOUSEWHEEL)
            {
                Keys().wheelUnits += GET_WHEEL_DELTA_WPARAM(sent.wParam);
            }
            return CallNextHookEx(nullptr, code, removed, message);
        }

        bool IsValid(int key)
        {
            return key > 0 && key < kKeyCount;
        }

        bool IsOurWindowInFront()
        {
            const HWND window = GetForegroundWindow();
            if (!window)
            {
                return false;
            }
            DWORD processId = 0;
            GetWindowThreadProcessId(window, &processId);
            return processId == GetCurrentProcessId();
        }
    }

    void Update()
    {
        State& keys = Keys();
        const bool focused = IsOurWindowInFront();
        // On the frame the window comes back to the front, keys that are already held (Alt from
        // Alt+Tab, say) count as held, not as new presses.
        const bool regainedFocus = focused && !keys.focused;
        keys.focused = focused;

        if (!keys.wheelHook)
        {
            // The game reads its messages in the thread that also calls this.
            keys.wheelHook = SetWindowsHookExW(WH_GETMESSAGE, CountWheel, nullptr, GetCurrentThreadId());
        }
        keys.wheel = focused ? static_cast<float>(keys.wheelUnits) / WHEEL_DELTA : 0.0f;
        keys.wheelUnits = 0;

        const Clock::time_point now = Clock::now();
        for (int key = 1; key < kKeyCount; ++key)
        {
            const bool isDown = focused && (GetAsyncKeyState(key) & 0x8000) != 0;
            const bool wasDown = keys.down[key];
            keys.down[key] = isDown;
            keys.pressed[key] = isDown && !wasDown && !regainedFocus;
            keys.repeated[key] = false;
            // Losing the window's focus is not letting go of the key.
            keys.released[key] = focused && wasDown && !isDown;

            if (keys.pressed[key])
            {
                keys.nextRepeat[key] = now + kRepeatDelay;
            }
            else if (isDown && wasDown && now >= keys.nextRepeat[key])
            {
                keys.repeated[key] = true;
                keys.nextRepeat[key] = now + kRepeatInterval;
            }
        }
    }

    bool IsDown(int key)
    {
        return IsValid(key) && Keys().down[key];
    }

    bool Pressed(int key)
    {
        return IsValid(key) && Keys().pressed[key];
    }

    bool PressedOrRepeated(int key)
    {
        return IsValid(key) && (Keys().pressed[key] || Keys().repeated[key]);
    }

    bool Released(int key)
    {
        return IsValid(key) && Keys().released[key];
    }

    float Wheel()
    {
        return Keys().wheel;
    }

    void Consume()
    {
        State& keys = Keys();
        keys.pressed.fill(false);
        keys.repeated.fill(false);
        keys.released.fill(false);
        keys.wheel = 0.0f;
    }

    bool WindowFocused()
    {
        return Keys().focused;
    }
}
