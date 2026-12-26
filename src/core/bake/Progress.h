// How far a long work is, for a bar on the screen.
//
// The work consists of steps, and each of them is known to take about the same share of the time on every computer. So the
// bar can go on within a step: as fast as the steps before it went.

#pragma once

#include <algorithm>
#include <chrono>
#include <mutex>

namespace parallax::bake
{
    class Progress
    {
    public:
        // The step before is done, and the next one takes this share of the whole time.
        void Begin(float share)
        {
            const std::lock_guard lock(mutex_);
            const Clock::time_point now = Clock::now();
            if (step_ == 0.0f && done_ == 0.0f)
            {
                start_ = now;
            }
            done_ += step_;
            step_ = share;
            stepStart_ = now;
        }

        // 0 to 1. Any thread may ask.
        float Now() const
        {
            const std::lock_guard lock(mutex_);
            // Before the first step ends, nobody knows how fast this computer is.
            const float spent = Seconds(start_, stepStart_);
            const float inStep = done_ > 0.0f ? Seconds(stepStart_, Clock::now()) * done_ / std::max(spent, 0.001f) : 0.0f;
            return std::min(done_ + std::min(inStep, step_), 1.0f);
        }

    private:
        using Clock = std::chrono::steady_clock;

        static float Seconds(Clock::time_point from, Clock::time_point to)
        {
            return std::chrono::duration<float>(to - from).count();
        }

        mutable std::mutex mutex_;
        Clock::time_point start_{};
        Clock::time_point stepStart_{};
        float done_ = 0.0f;
        float step_ = 0.0f;
    };
}
