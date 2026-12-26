// Spreads work over the cores of the processor.
//
//     Workers workers(4);
//     workers.ForEach(tiles.size(), [&](std::size_t i) { Bake(tiles[i]); });

#pragma once

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <functional>
#include <stdexcept>

namespace parallax::bake
{
    // Somebody asked for the work to stop, for example because the player quits the game.
    class Stopped : public std::runtime_error
    {
    public:
        Stopped() : std::runtime_error("the work was stopped")
        {
        }
    };

    class Workers
    {
    public:
        // `stop` can be set from outside at any time. The work then ends with the exception Stopped.
        explicit Workers(int count, const std::atomic<bool>* stop = nullptr);

        // As many threads as the processor has cores, without one that stays free for the game.
        static int SensibleCount();

        int Count() const
        {
            return count_;
        }

        // The same workers, but not more than this number of them: for work that takes much memory.
        Workers AtMost(int count) const
        {
            return Workers(std::min(count, count_), stop_);
        }

        // Calls job(i) for every i below `count`, several at once and in no fixed order, and waits for all of them.
        // An exception of a job ends the others and comes out here.
        void ForEach(std::size_t count, const std::function<void(std::size_t)>& job) const;

        void ThrowIfStopped() const;

    private:
        int count_;
        const std::atomic<bool>* stop_;
    };
}
