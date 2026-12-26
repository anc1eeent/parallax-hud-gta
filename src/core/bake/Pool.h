// Lends out things that take long to make, such as large pictures, to one job after the other.
//
//     Pool<Picture> pictures;
//     workers.ForEach(count, [&](std::size_t i) { const auto picture = pictures.Borrow(); picture->Draw(i); });
//
// Variables of a thread (thread_local) would do the same, but in a library that the game loads late they are neither
// aligned nor freed reliably.

#pragma once

#include <memory>
#include <mutex>
#include <utility>
#include <vector>

namespace parallax::bake
{
    template <typename T>
    class Pool
    {
    public:
        // Gives the thing back when it goes away.
        class Loan
        {
        public:
            Loan(Pool& pool, std::unique_ptr<T> thing) : pool_(pool), thing_(std::move(thing))
            {
            }

            ~Loan()
            {
                const std::lock_guard lock(pool_.mutex_);
                pool_.free_.push_back(std::move(thing_));
            }

            Loan(const Loan&) = delete;
            Loan& operator=(const Loan&) = delete;

            T* operator->() const
            {
                return thing_.get();
            }

        private:
            Pool& pool_;
            std::unique_ptr<T> thing_;
        };

        Loan Borrow()
        {
            std::unique_ptr<T> thing;
            {
                const std::lock_guard lock(mutex_);
                if (!free_.empty())
                {
                    thing = std::move(free_.back());
                    free_.pop_back();
                }
            }
            return Loan(*this, thing ? std::move(thing) : std::make_unique<T>());
        }

    private:
        std::mutex mutex_;
        std::vector<std::unique_ptr<T>> free_;
    };
}
