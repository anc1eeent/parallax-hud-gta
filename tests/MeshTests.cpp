#include "doctest/doctest.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "core/bake/PointIndex.h"
#include "core/bake/Polygons.h"
#include "core/bake/Simplify.h"

using namespace parallax;
using namespace parallax::bake;

namespace
{
    // A square of ground with a height for each place, as two triangles for each cell.
    template <typename HeightOf>
    std::vector<Shape> MakeSurface(int cells, float size, HeightOf&& heightOf)
    {
        std::vector<Shape> shapes;
        const auto corner = [&](int x, int y)
        {
            const float px = static_cast<float>(x) * size;
            const float py = static_cast<float>(y) * size;
            return Vec3{px, py, heightOf(px, py)};
        };
        for (int y = 0; y < cells; ++y)
        {
            for (int x = 0; x < cells; ++x)
            {
                shapes.push_back({corner(x, y), corner(x + 1, y), corner(x + 1, y + 1)});
                shapes.push_back({corner(x, y), corner(x + 1, y + 1), corner(x, y + 1)});
            }
        }
        return shapes;
    }

    float AreaOf(const Mesh& mesh)
    {
        float area = 0.0f;
        for (std::size_t i = 0; i < mesh.TriangleCount(); ++i)
        {
            const auto [a, b, c] = mesh.At(i);
            area += Length(Cross(b - a, c - a)) / 2.0f;
        }
        return area;
    }
}

TEST_CASE("welding joins the corners of neighbors")
{
    const Mesh mesh = Weld(MakeSurface(10, 2.0f, [](float, float) { return 0.0f; }));
    CHECK(mesh.corners.size() == 121);
    CHECK(mesh.TriangleCount() == 200);

    // Two kinds of ground keep their own corners at their border.
    Welder welder;
    const Shape left{{{0, 0, 0}, {1, 0, 0}, {1, 1, 0}}};
    const Shape right{{{1, 0, 0}, {2, 0, 0}, {1, 1, 0}}};
    welder.Add(left, 1);
    welder.Add(right, 2);
    welder.Add({{{0, 0, 0}, {0.001f, 0, 0}, {1, 1, 0}}}, 1); // only a line
    CHECK(welder.Kinds() == std::vector<std::uint8_t>{1, 1, 1, 2, 2, 2});
    CHECK(welder.Take().TriangleCount() == 2);
}

TEST_CASE("simplifying keeps the shape and leaves few triangles")
{
    Mesh flat = Weld(MakeSurface(40, 1.0f, [](float, float) { return 3.0f; }));
    Simplify(flat, 0.1f);
    CHECK(flat.TriangleCount() < 20);
    CHECK(AreaOf(flat) == doctest::Approx(1600.0f));

    Mesh hill = Weld(MakeSurface(40, 1.0f, [](float x, float y) { return 6.0f * std::sin(x * 0.15f) * std::sin(y * 0.15f); }));
    const float area = AreaOf(hill);
    Simplify(hill, 0.2f);
    CHECK(hill.TriangleCount() > 20);
    CHECK(hill.TriangleCount() < 1000);
    CHECK(AreaOf(hill) == doctest::Approx(area).epsilon(0.02));
}

TEST_CASE("locked corners stay where they are")
{
    Mesh mesh = Weld(MakeSurface(20, 1.0f, [](float, float) { return 0.0f; }));
    std::vector<std::uint8_t> locked;
    std::vector<std::uint8_t> kinds(mesh.corners.size());
    for (const Vec3& corner : mesh.corners)
    {
        locked.push_back(corner.x == 0.0f);
    }
    Simplify(mesh, 0.5f, locked);
    DropUnusedCorners(mesh, kinds);
    CHECK(kinds.size() == mesh.corners.size());
    CHECK(std::ranges::count_if(mesh.corners, [](const Vec3& corner) { return corner.x == 0.0f; }) == 21);
    CHECK(mesh.corners.size() < 60);
}

TEST_CASE("areas can be joined, cut and grown")
{
    const Rectangle first{0, 0, 10, 10};
    const Rectangle second{5, 0, 15, 10};
    const Area a = Area::FromRectangles({&first, 1});
    const Area b = Area::FromRectangles({&second, 1});
    CHECK(a.Joined(b).SquareMeters() == doctest::Approx(150.0));
    CHECK(a.Common(b).SquareMeters() == doctest::Approx(50.0));
    CHECK(a.Without(b).SquareMeters() == doctest::Approx(50.0));
    CHECK(a.Grown(1.0f, Corner::Sharp).SquareMeters() == doctest::Approx(144.0));
    CHECK(a.Contains(5.0f, 5.0f));
    CHECK_FALSE(a.Contains(12.0f, 5.0f));

    const Rectangle inner{4, 4, 6, 6};
    const Area ring = a.Without(Area::FromRectangles({&inner, 1}));
    CHECK(ring.SquareMeters() == doctest::Approx(96.0));
    CHECK(ring.WithoutSmall(0.0f, 5.0f).SquareMeters() == doctest::Approx(100.0));
    double covered = 0.0;
    const std::vector<Vec3> corners = ring.Triangles();
    REQUIRE(corners.size() % 3 == 0);
    for (std::size_t i = 0; i < corners.size(); i += 3)
    {
        covered += std::fabs(Cross(corners[i + 1] - corners[i], corners[i + 2] - corners[i]).z) / 2.0;
    }
    CHECK(covered == doctest::Approx(96.0));
}

TEST_CASE("the nearest points are found")
{
    std::vector<Vec3> points;
    for (int i = 0; i < 400; ++i)
    {
        points.push_back({static_cast<float>((i * 7919) % 5000) - 2500.0f, static_cast<float>((i * 104729) % 5000) - 2500.0f});
    }
    const PointIndex index(points);
    for (int i = 0; i < 50; ++i)
    {
        const Vec3 place{static_cast<float>((i * 977) % 5400) - 2700.0f, static_cast<float>((i * 3571) % 5400) - 2700.0f};
        std::vector<float> distances;
        for (const Vec3& point : points)
        {
            distances.push_back(FlatDistance(point, place));
        }
        std::ranges::sort(distances);
        const auto found = index.Nearest<3>(place);
        for (std::size_t j = 0; j < found.size(); ++j)
        {
            CHECK(found[j].distance == doctest::Approx(distances[j]));
        }
        int count = 0;
        index.ForEachWithin(place, 300.0f, [&count](std::uint32_t, float) { ++count; });
        CHECK(count == std::ranges::count_if(distances, [](float distance) { return distance <= 300.0f; }));
    }
}
