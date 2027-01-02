#include "doctest/doctest.h"

#include <cmath>
#include <optional>
#include <tuple>
#include <utility>
#include <vector>

#include "core/Presence.h"
#include "core/map/Camera.h"
#include "core/map/Follow.h"
#include "core/map/Guide.h"
#include "core/map/PlainColors.h"

using namespace parallax;
using map::Vector;

namespace
{
    map::HeightGrid Flat(float height)
    {
        return {3, 3000.0f, std::vector<float>(9, height)};
    }

    map::Heights FlatLand(float ground = 0.0f, float obstacles = 0.0f)
    {
        return {Flat(ground), Flat(obstacles), Flat(ground)};
    }

    // Where a place is on the small map: from -1 at the left and at the bottom to 1 at the right and at the top.
    map::ScreenPoint On(const map::Camera& camera, const Vector& place)
    {
        const auto [x, y, z, w] = map::Project(camera, place.x, place.y, place.z);
        return {x / w, y / w};
    }

    constexpr float kAspect = 354.0f / 213.0f;
    constexpr float kRight = 1.5707963f;

    // 200 m to the north, 100 m to the east, 100 m to the north again, with rounded corners.
    std::vector<Vector> Stairs()
    {
        return {{0, 0, 0}, {0, 190, 0}, {3, 197, 0}, {10, 200, 0}, {90, 200, 0}, {97, 203, 0}, {100, 210, 0}, {100, 300, 0}};
    }
}

TEST_CASE("the player stays in the lower part of the small map")
{
    for (const auto& [turn, travel, obstacles] : {std::tuple(0.0f, map::Travel::OnFoot, 0.0f),
                                                 std::tuple(2.1f, map::Travel::Driving, 0.0f),
                                                 std::tuple(-0.7f, map::Travel::OnFoot, 320.0f),
                                                 std::tuple(5.0f, map::Travel::Flying, 0.0f)})
    {
        const Vector place{400.0f, -300.0f, 20.0f};
        map::FollowMotion motion;
        const map::Heights heights = FlatLand(20.0f, obstacles);
        motion.Update({place, turn, 15.0f, travel}, 0.016f, heights);
        const map::ScreenPoint player = On(motion.MakeCamera(kAspect), {place.x, place.y, motion.Ground()});
        CHECK(player.x == doctest::Approx(0.0f).epsilon(0.001));
        CHECK(player.y == doctest::Approx(-0.42f).epsilon(0.005));
        // What lies ahead is above.
        const Vector ahead{place.x + std::sin(turn) * 50.0f, place.y + std::cos(turn) * 50.0f, 20.0f};
        const map::ScreenPoint next = On(motion.MakeCamera(kAspect), ahead);
        CHECK(next.x == doctest::Approx(0.0f).epsilon(0.001));
        CHECK(next.y > player.y + 0.05f);
    }
}

TEST_CASE("the small map sees farther when the player drives fast, but not at once")
{
    const map::Heights heights = FlatLand();
    map::FollowMotion motion;
    motion.Update({{0, 0, 0}, 0.0f, 0.0f, map::Travel::Driving}, 0.016f, heights);
    const float slow = motion.Current().distance;
    motion.Update({{0, 1, 0}, 0.0f, 50.0f, map::Travel::Driving}, 0.016f, heights);
    CHECK(motion.Current().distance < slow * 1.05f);
    for (int i = 0; i < 600; ++i)
    {
        motion.Update({{0, 1, 0}, 0.0f, 50.0f, map::Travel::Driving}, 0.016f, heights);
    }
    CHECK(motion.Current().distance > slow * 1.5f);

    // A loaded game or a door is a cut.
    motion.Update({{900, 900, 0}, 0.0f, 0.0f, map::Travel::Driving}, 0.016f, heights);
    CHECK(motion.Current().distance == doctest::Approx(slow));
}

TEST_CASE("a guide knows what is left of a route and how far away the player is")
{
    map::Guide guide;
    CHECK(guide.Empty());
    CHECK(guide.Follow({0, 0, 0}) == 0.0f);

    guide.Start(Stairs(), {});
    CHECK(guide.Follow({0, 0, 0}) == doctest::Approx(0.0f));
    const float whole = guide.Left();
    CHECK(whole == doctest::Approx(390.5f).epsilon(0.01));
    CHECK(guide.Follow({6, 100, 0}) == doctest::Approx(6.0f));
    CHECK(guide.Left() == doctest::Approx(whole - 100.0f));

    const std::vector<Vector> ahead = guide.Ahead(50.0f);
    REQUIRE(ahead.size() == 2);
    CHECK(ahead.front().y == doctest::Approx(100.0f));
    CHECK(ahead.back().y == doctest::Approx(150.0f));
    CHECK(guide.Ahead(10000.0f).back().y == doctest::Approx(300.0f));

    // A stop is a point of its own, wherever the other points are.
    const std::vector<Vector> stopped = guide.Ahead(50.0f, 30.0f);
    REQUIRE(stopped.size() == 3);
    CHECK(stopped[1].y == doctest::Approx(130.0f));
    CHECK(stopped.back().y == doctest::Approx(150.0f));
    CHECK(guide.Ahead(120.0f, 30.0f)[1].y == doctest::Approx(130.0f));
    CHECK(guide.Ahead(20.0f, 30.0f).size() == 2); // behind the end of the part

    guide.Follow({100, 300, 0});
    CHECK(guide.Left() == doctest::Approx(0.0f));
    CHECK_FALSE(guide.NextTurn());
}

TEST_CASE("a guide doesn't jump to a later part of a route that passes the same place")
{
    // A kilometer to the north and back beside it.
    map::Guide guide;
    guide.Start({{0, 0, 0}, {0, 1000, 0}, {10, 1000, 0}, {10, 0, 0}}, {});
    guide.Follow({9, 100, 0});
    CHECK(guide.Left() == doctest::Approx(1910.0f));
}

TEST_CASE("a bend is a turn only at a junction")
{
    const std::vector<Vector> junctions{{0, 100, 0}, {0, 200, 0}, {100, 200, 0}};
    map::Guide guide;
    guide.Start(Stairs(), junctions);
    guide.Follow({0, 0, 0});
    std::optional<map::Guide::Turn> turn = guide.NextTurn();
    REQUIRE(turn);
    CHECK(turn->distance == doctest::Approx(197.0f).epsilon(0.02));
    CHECK(turn->angle == doctest::Approx(kRight).epsilon(0.02));

    guide.Follow({50, 200, 0});
    turn = guide.NextTurn();
    REQUIRE(turn);
    CHECK(turn->angle == doctest::Approx(-kRight).epsilon(0.02));
    CHECK(turn->distance == doctest::Approx(47.0f).epsilon(0.05));

    guide.Start(Stairs(), {});
    CHECK_FALSE(guide.NextTurn());
}

TEST_CASE("the simple map is light by day, dark at night and something between at dawn and at dusk")
{
    CHECK(map::Darkness(12.0f) == 0.0f);
    CHECK(map::Darkness(7.0f) == doctest::Approx(0.0f));
    CHECK(map::Darkness(19.5f) == doctest::Approx(0.0f));
    for (const float night : {0.0f, 3.0f, 5.5f, 21.0f, 23.99f})
    {
        CHECK(map::Darkness(night) == 1.0f);
    }
    for (const auto& [earlier, later] : {std::pair(5.6f, 6.9f), std::pair(20.9f, 19.6f)}) // from dark to light
    {
        CHECK(map::Darkness(earlier) > map::Darkness(later));
        CHECK(map::Darkness(earlier) < 1.0f);
        CHECK(map::Darkness(later) > 0.0f);
    }

    const map::PlainColors light{.land = 0xFF8000, .water = 0x0000FF, .road = 0xFFFFFF};
    const map::PlainColors dark{.land = 0x008000, .water = 0x000001, .road = 0x000000};
    CHECK(Mix(light, dark, 0.0f) == light);
    CHECK(Mix(light, dark, 1.0f) == dark);
    const map::PlainColors middle = Mix(light, dark, 0.5f);
    CHECK(middle.land == 0x808000);
    CHECK(middle.water == 0x000080);
    CHECK(middle.road == 0x808080);
}

TEST_CASE("a part of the HUD comes at once, stays a while and goes slowly")
{
    Presence part;
    part.Update(0.1f, false);
    CHECK(part.Opacity() == 0.0f);
    part.Show(1.0f);
    part.Update(0.1f, false);
    part.Update(0.1f, false);
    CHECK(part.Opacity() == 1.0f);
    for (int i = 0; i < 9; ++i)
    {
        part.Update(0.1f, false);
    }
    CHECK(part.Opacity() > 0.0f);
    for (int i = 0; i < 10; ++i)
    {
        part.Update(0.1f, false);
    }
    CHECK(part.Opacity() == 0.0f);
    part.Update(0.2f, true);
    CHECK(part.Opacity() == 1.0f);
}

TEST_CASE("the first value isn't a change")
{
    Watched<int> money;
    CHECK_FALSE(money.Changed(350));
    CHECK_FALSE(money.Changed(350));
    CHECK(money.Changed(400));
    money.Forget();
    CHECK_FALSE(money.Changed(0));
}
