#include "core/bake/Workers.h"

#include <algorithm>
#include <exception>
#include <mutex>
#include <system_error>
#include <thread>
#include <vector>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif

namespace parallax::bake
{
    namespace
    {
        // The game goes first: the workers only take the time that it leaves.
        void StepBack()
        {
#if defined(_WIN32)
            SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
#endif
        }
    }

    Workers::Workers(int count, const std::atomic<bool>* stop) : count_(std::max(1, count)), stop_(stop)
    {
    }

    int Workers::SensibleCount()
    {
        // Every worker needs memory of its own, and a 32-bit game has little of it.
        constexpr int kMost = 8;
        const int cores = static_cast<int>(std::thread::hardware_concurrency());
        return std::clamp(cores - 1, 1, kMost);
    }

    void Workers::ThrowIfStopped() const
    {
        if (stop_ != nullptr && stop_->load(std::memory_order_relaxed))
        {
            throw Stopped();
        }
    }

    void Workers::ForEach(std::size_t count, const std::function<void(std::size_t)>& job) const
    {
        std::atomic<std::size_t> next = 0;
        std::atomic<bool> failed = false;
        std::exception_ptr error;
        std::mutex mutex;
        const auto work = [&]
        {
            try
            {
                for (std::size_t i = next++; i < count && !failed; i = next++)
                {
                    ThrowIfStopped();
                    job(i);
                }
            }
            catch (...)
            {
                const std::lock_guard lock(mutex);
                if (!failed.exchange(true))
                {
                    error = std::current_exception();
                }
            }
        };

        // This thread works too.
        std::vector<std::jthread> threads;
        const std::size_t others = std::min<std::size_t>(count_ - 1, count > 0 ? count - 1 : 0);
        try
        {
            for (std::size_t i = 0; i < others; ++i)
            {
                threads.emplace_back([&work]
                {
                    StepBack();
                    work();
                });
            }
        }
        catch (const std::system_error&)
        {
            // The system has no room for more threads. The ones that there are do all of the work.
        }
        work();
        threads.clear(); // waits for them
        if (error)
        {
            std::rethrow_exception(error);
        }
    }
}
