#include "doctest/doctest.h"

#include <cmath>
#include <cstdint>
#include <optional>
#include <vector>

#include "core/map/Roads.h"

using namespace parallax::map;

namespace
{
    // Junctions, and straight roads between them.
    struct Plan
    {
        std::vector<Vector> junctions;
        std::vector<Road> roads;
        std::vector<Vector> points;

        void Add(std::uint32_t from, std::uint32_t to, std::uint32_t flags = kForth | kBack | kDrawn)
        {
            const Vector& a = junctions[from];
            const Vector& b = junctions[to];
            roads.push_back({from, to, static_cast<std::uint32_t>(points.size()), 2, flags, std::hypot(a.x - b.x, a.y - b.y)});
            points.push_back(a);
            points.push_back(b);
        }

        Roads Build() const
        {
            return Roads(junctions, roads, points);
        }
    };

    // A street from west to east with a corner at its end, and north of it a path over a field that leads nowhere.
    Plan TownAndField()
    {
        Plan plan;
        plan.junctions = {{0, 0, 0}, {1000, 0, 0}, {1000, 500, 0}, {0, 100, 0}, {200, 100, 0}};
        plan.Add(0, 1);
        plan.Add(1, 2);
        plan.Add(3, 4, kForth | kBack);
        return plan;
    }

    void CheckPlace(const Vector& place, float x, float y)
    {
        CHECK(place.x == doctest::Approx(x));
        CHECK(place.y == doctest::Approx(y));
    }
}

TEST_CASE("a route follows the roads")
{
    const std::optional<Route> route = TownAndField().Build().FindRoute({100, -10, 0}, {1010, 400, 0});
    REQUIRE(route);
    CheckPlace(route->points.front(), 100, 0);
    CheckPlace(route->points.back(), 1000, 400);
    CHECK(route->length == doctest::Approx(900 + 400));
}

TEST_CASE("a path that leads nowhere doesn't keep a route from the roads")
{
    const Roads roads = TownAndField().Build();
    SUBCASE("at the player")
    {
        const std::optional<Route> route = roads.FindRoute({100, 95, 0}, {1010, 400, 0});
        REQUIRE(route);
        CheckPlace(route->points.front(), 100, 0);
        CheckPlace(route->points.back(), 1000, 400);
        CHECK(route->length == doctest::Approx(900 + 400));
    }
    SUBCASE("at the waypoint")
    {
        const std::optional<Route> route = roads.FindRoute({1010, 400, 0}, {100, 95, 0});
        REQUIRE(route);
        CheckPlace(route->points.front(), 1000, 400);
        CheckPlace(route->points.back(), 100, 0);
    }
}

TEST_CASE("a route between two paths that lead nowhere takes the roads")
{
    Plan plan = TownAndField();
    plan.junctions.push_back({1100, 400, 0});
    plan.junctions.push_back({1100, 500, 0});
    plan.Add(5, 6, kForth | kBack);
    const std::optional<Route> route = plan.Build().FindRoute({100, 95, 0}, {1095, 450, 0});
    REQUIRE(route);
    CheckPlace(route->points.front(), 100, 0);
    CheckPlace(route->points.back(), 1000, 450);
}

TEST_CASE("a route along a path that leads nowhere stays on it")
{
    const std::optional<Route> route = TownAndField().Build().FindRoute({20, 101, 0}, {180, 101, 0});
    REQUIRE(route);
    CheckPlace(route->points.front(), 20, 100);
    CheckPlace(route->points.back(), 180, 100);
    CHECK(route->length == doctest::Approx(160));
}

TEST_CASE("without roads there is no route")
{
    CHECK_FALSE(Roads().FindRoute({0, 0, 0}, {100, 0, 0}));
}
