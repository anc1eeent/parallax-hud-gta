#include "doctest/doctest.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <set>
#include <stdexcept>
#include <thread>
#include <vector>

#include "core/bake/Pattern.h"
#include "core/bake/Pool.h"
#include "core/bake/Progress.h"
#include "core/bake/Sets.h"
#include "core/bake/Workers.h"

using namespace parallax::bake;

TEST_CASE("workers do every job once")
{
    for (const int count : {1, 4})
    {
        const Workers workers(count);
        std::vector<std::atomic<int>> done(1000);
        workers.ForEach(done.size(), [&](std::size_t i) { ++done[i]; });
        CHECK(std::all_of(done.begin(), done.end(), [](const std::atomic<int>& value) { return value == 1; }));
        workers.ForEach(0, [](std::size_t) { FAIL("there is nothing to do"); });
    }
    CHECK(Workers::SensibleCount() >= 1);
    CHECK(Workers(8).AtMost(3).Count() == 3);
    CHECK(Workers(2).AtMost(3).Count() == 2);
}

TEST_CASE("an error of one worker ends the work and comes out")
{
    const Workers workers(4);
    std::atomic<int> done = 0;
    CHECK_THROWS_AS(workers.ForEach(100000,
                                    [&](std::size_t i)
                                    {
                                        if (i == 50)
                                        {
                                            throw std::runtime_error("no");
                                        }
                                        ++done;
                                    }),
                    std::runtime_error);
    CHECK(done < 100000);
}

TEST_CASE("the work can be stopped from outside")
{
    std::atomic<bool> stop = false;
    const Workers workers(2, &stop);
    std::atomic<int> done = 0;
    CHECK_THROWS_AS(workers.ForEach(100000,
                                    [&](std::size_t)
                                    {
                                        if (++done == 100)
                                        {
                                            stop = true;
                                        }
                                    }),
                    Stopped);
    CHECK(done < 1000);
    CHECK_THROWS_AS(workers.AtMost(1).ThrowIfStopped(), Stopped);
}

TEST_CASE("progress only grows, and goes on within a step")
{
    Progress progress;
    CHECK(progress.Now() == 0.0f);
    progress.Begin(0.5f);
    std::this_thread::sleep_for(std::chrono::milliseconds(40));
    progress.Begin(0.5f);
    const float start = progress.Now();
    CHECK(start >= 0.5f);
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
    CHECK(progress.Now() > start);
    std::this_thread::sleep_for(std::chrono::milliseconds(120));
    CHECK(progress.Now() == doctest::Approx(1.0f));
}

TEST_CASE("a pool lends the same thing again")
{
    Pool<std::vector<int>> pool;
    const std::vector<int>* first = nullptr;
    {
        const auto loan = pool.Borrow();
        loan->push_back(1);
        first = loan.operator->();
        const auto other = pool.Borrow();
        CHECK(other.operator->() != first);
    }
    std::set<const std::vector<int>*> known;
    const auto a = pool.Borrow();
    const auto b = pool.Borrow();
    known.insert({a.operator->(), b.operator->()});
    CHECK(known.contains(first));
}

TEST_CASE("sets join numbers into groups")
{
    Sets sets(6);
    sets.Join(4, 1);
    sets.Join(5, 4);
    sets.Join(2, 3);
    CHECK(sets.Find(5) == 1);
    CHECK(sets.Number() == 3);
    CHECK(sets.Group(0) == 0);
    CHECK(sets.Group(1) == 1);
    CHECK(sets.Group(5) == 1);
    CHECK(sets.Group(3) == 2);
}

TEST_CASE("patterns find names like regular expressions do")
{
    const Pattern pattern(R"(^road|grass\d|sand$|(?<!un)paved)");
    CHECK(pattern.IsIn("road_1"));
    CHECK_FALSE(pattern.IsIn("the_road"));
    CHECK(pattern.IsIn("tall_grass7"));
    CHECK_FALSE(pattern.IsIn("grassy"));
    CHECK(pattern.IsIn("wetsand"));
    CHECK_FALSE(pattern.IsIn("sandy"));
    CHECK(pattern.IsIn("newpaved"));
    CHECK_FALSE(pattern.IsIn("unpaved"));
}
