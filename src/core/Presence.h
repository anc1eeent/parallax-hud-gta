// When a part of the HUD is on the screen: as long as there is a reason for it, and a few seconds more. It comes at once and
// goes slowly.

#pragma once

#include <algorithm>

namespace parallax
{
    class Presence
    {
    public:
        // Keeps the part on the screen for at least so many seconds from now.
        void Show(float seconds)
        {
            left_ = std::max(left_, seconds);
        }

        // Call once per frame. `needed`: there is a reason to show it now.
        void Update(float seconds, bool needed)
        {
            constexpr float kComeSeconds = 0.15f;
            constexpr float kGoSeconds = 0.45f;
            const bool shown = needed || left_ > 0.0f;
            left_ = std::max(left_ - seconds, 0.0f);
            opacity_ = std::clamp(opacity_ + (shown ? seconds / kComeSeconds : -seconds / kGoSeconds), 0.0f, 1.0f);
        }

        // True until the time of Show() is over.
        bool IsHeld() const
        {
            return left_ > 0.0f;
        }

        float Opacity() const
        {
            return opacity_;
        }

    private:
        float left_ = 0.0f;
        float opacity_ = 0.0f;
    };

    // Tells when a value has changed since the last frame.
    template <class T>
    class Watched
    {
    public:
        // The first value isn't a change.
        bool Changed(const T& value)
        {
            const bool changed = known_ && value != value_;
            known_ = true;
            value_ = value;
            return changed;
        }

        void Forget()
        {
            known_ = false;
        }

    private:
        T value_{};
        bool known_ = false;
    };
}
