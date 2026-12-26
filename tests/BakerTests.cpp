#include "doctest/doctest.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <sstream>
#include <string>
#include <vector>

#include "GameFiles.h"
#include "SceneReader.h"
#include "core/bake/Progress.h"
#include "core/bake/Workers.h"
#include "core/files/Bytes.h"
#include "games/sa/bake/Baker.h"
#include "games/sa/bake/SurfaceNames.h"

using namespace parallax;
using namespace parallax::sa::baker;

namespace
{
    // An island in the sea, with a street across it, a house, a mast and a tree.
    class TinyGame
    {
    public:
        TinyGame()
        {
            test::Shape island;
            island.textures = {"grasstype4", "sandnew_law"};
            constexpr int kCells = 24;
            constexpr float kSize = 20.0f;
            constexpr int kStreetStart = 4;
            const auto corner = [](int x, int y)
            {
                const float px = (static_cast<float>(x) - kCells / 2.0f) * kSize;
                const float py = (static_cast<float>(y) - kCells / 2.0f) * kSize;
                const float fromEdge = static_cast<float>(kCells) * kSize / 2.0f - std::max(std::fabs(px), std::fabs(py));
                return Vec3{px, py, std::min(kHeight, fromEdge * 0.25f - 6.0f)};
            };
            for (int y = 0; y < kCells; ++y)
            {
                for (int x = 0; x < kCells; ++x)
                {
                    const bool isStreet = y == kCells / 2 && x >= kStreetStart && x < kCells - kStreetStart;
                    if (isStreet)
                    {
                        continue;
                    }
                    const bool isBeach = corner(x, y).z < 3.0f || corner(x + 1, y + 1).z < 3.0f;
                    island.AddQuad(corner(x, y), corner(x + 1, y), corner(x + 1, y + 1), corner(x, y + 1), isBeach ? 1 : 0);
                }
            }
            test::Shape street;
            street.textures = {"vegasroad1_256"};
            street.AddQuad({-160, 0, kHeight}, {160, 0, kHeight}, {160, 20, kHeight}, {-160, 20, kHeight}, 0);
            test::Shape house;
            house.textures = {"brickwall", "dirtyroof"};
            house.AddBox({-12, -9, 0}, {12, 9, 14}, 0);
            test::Shape mast;
            mast.textures = {"radiomast"};
            mast.mask = "radiomasta";
            mast.AddQuad({-2, 0, 0}, {2, 0, 0}, {2, 0, 40}, {-2, 0, 40}, 0);
            test::Shape tree;
            tree.textures = {"leaves"};
            tree.AddBox({-3, -3, 3}, {3, 3, 9}, 0);

            std::vector<Vec3> nodes;
            for (int i = 0; i <= 7; ++i)
            {
                nodes.push_back({-145.0f + 41.0f * static_cast<float>(i), 10.0f, kHeight});
            }
            // All of them have to lie in one square of the path files, so the whole island lies a little to the side.
            for (Vec3& node : nodes)
            {
                node = node + kPlace;
            }
            const std::uint16_t square = test::SquareOf(nodes[0]);
            folder_.Write("models/gta3.img",
                          test::MakeArchive({{"island.dff", test::MakeModel(island)},
                                             {"street.dff", test::MakeModel(street)},
                                             {"house.dff", test::MakeModel(house)},
                                             {"mast.dff", test::MakeModel(mast)},
                                             {"veg_tree.dff", test::MakeModel(tree)},
                                             {"tiny.txd", test::MakeTextures({{"grasstype4", 8, 0xFF40A040, false},
                                                                              {"sandnew_law", 8, 0xFFE0D090, false},
                                                                              {"vegasroad1_256", 8, 0xFF606060, false},
                                                                              {"brickwall", 8, 0xFFA05040, false},
                                                                              {"radiomast", 32, 0xFFA0A0A0, true},
                                                                              {"leaves", 8, 0xFF208020, true}})},
                                             {"nodes" + std::to_string(square) + ".dat", test::MakeRoads(square, nodes, 1, 1)}}));
            folder_.Write("data/gta.dat", "IDE DATA\\MAPS\\tiny.IDE\nIPL DATA\\MAPS\\tiny.IPL\n");
            folder_.Write("data/maps/tiny.ide", "objs\n1, island, tiny, 299, 0\n2, street, tiny, 299, 0\n3, house, tiny, 299, 0\n"
                                                "4, mast, tiny, 299, 4\n5, veg_tree, tiny, 299, 4\nend\n");
            folder_.Write("data/maps/tiny.ipl", "inst\n"
                                                "1, island, 0, 400, 400, 0, 0, 0, 0, 1, -1\n"
                                                "2, street, 0, 400, 400, 0, 0, 0, 0, 1, -1\n"
                                                "3, house, 0, 460, 440, 10, 0, 0, 0, 1, -1\n"
                                                "4, mast, 0, 340, 440, 10, 0, 0, 0, 1, -1\n"
                                                "5, veg_tree, 0, 340, 340, 10, 0, 0, 0, 1, -1\n"
                                                "end\n");
            folder_.Write("data/water.dat", "processed\n"
                                            "-3000 -3000 0 0 0 0 0 3000 -3000 0 0 0 0 0 "
                                            "-3000 3000 0 0 0 0 0 3000 3000 0 0 0 0 0 1\n");
        }

        static constexpr float kHeight = 10.0f;
        static constexpr Vec3 kPlace{400.0f, 400.0f, 0.0f};

        const test::Folder& Folder() const
        {
            return folder_;
        }

        std::string Bake(int threads) const
        {
            const bake::Workers workers(threads);
            bake::Progress progress;
            std::ostringstream file;
            BakeMap(folder_.Path(), workers, progress, file);
            return file.str();
        }

    private:
        test::Folder folder_;
    };
}

TEST_CASE("the names of textures tell what a surface is")
{
    CHECK(SurfaceOf("vegasroad1_256") == Surface::Tarmac);
    CHECK(SurfaceOf("grasstype4") == Surface::Grass);
    CHECK(SurfaceOf("sandnew_law") == Surface::Sand);
    CHECK(SurfaceOf("ws_sandstone2") != Surface::Sand);
    CHECK(SurfaceOf("roadsign_vgn") == Surface::Nothing);
    CHECK(SurfaceOf("redclifftop256") == Surface::Rock);
    CHECK(SurfaceOf("whatever") == Surface::Wall);
    CHECK(IsPatternOfBars("goldengate5_sfw"));
    CHECK_FALSE(IsPatternOfBars("brickwall"));
}

TEST_CASE("a tiny game becomes a map")
{
    const TinyGame game;
    const std::string data = game.Bake(3);
    const test::Scene scene = test::ReadScene(data);
    CHECK(scene.header.source == SourceOf(game.Folder().Path()));

    using map::Detail;
    using map::Layer;
    for (const Detail detail : {Detail::Full, Detail::Simple, Detail::Far})
    {
        CHECK(scene.CountTriangles(detail, Layer::Ground) > 10);
        CHECK(scene.CountTriangles(detail, Layer::Buildings) >= 10);
    }
    CHECK(scene.CountTriangles(Detail::Simple, Layer::Sea) > 100);
    CHECK(scene.CountTriangles(Detail::Full, Layer::Roads) >= 2);
    CHECK(scene.CountTriangles(Detail::Full, Layer::Lines) > 4);
    CHECK(scene.CountTriangles(Detail::Far, Layer::FarRoads) >= 2);
    CHECK(scene.CountTriangles(Detail::Full, Layer::Decks) == 0);
    CHECK(scene.patterns.size() == 1);
    CHECK(scene.bars.size() == 1);

    // Heights: the grids lie around the middle of the map.
    const auto at = [](const auto& grid, float cell, float x, float y)
    {
        const float middle = static_cast<float>(grid.Width()) / 2.0f;
        return grid.At(static_cast<int>(x / cell + middle), static_cast<int>(y / cell + middle));
    };
    const Vec3& place = TinyGame::kPlace;
    const float height = at(scene.surface, scene.surfaceCell, place.x, place.y + 60.0f) * map::kSurfaceStep;
    CHECK(height == doctest::Approx(TinyGame::kHeight).epsilon(0.01));
    CHECK(at(scene.surface, scene.surfaceCell, -1000.0f, 0.0f) == 0);
    CHECK(at(scene.ground, scene.header.gridCell, place.x, place.y) > 5.0f);
    CHECK(at(scene.obstacles, scene.header.gridCell, 460.0f, 440.0f) == doctest::Approx(24.0f).epsilon(0.02));
    CHECK(at(scene.obstacles, scene.header.gridCell, -1000.0f, 0.0f) == 0.0f);

    // Cars go both ways along the one street.
    REQUIRE(scene.roads.size() == 1);
    CHECK(scene.junctions.size() == 2);
    CHECK(scene.roads[0].flags == (map::kForth | map::kBack | map::kDrawn));
    CHECK(scene.roads[0].length == doctest::Approx(287.0f).epsilon(0.03));

    // The number of threads must not change anything.
    CHECK(game.Bake(1) == data);
}

TEST_CASE("the map has to be made again when a file of the game changes")
{
    const TinyGame game;
    const std::uint64_t source = SourceOf(game.Folder().Path());
    CHECK(source == SourceOf(game.Folder().Path()));
    game.Folder().Write("data/maps/tiny.ipl", "inst\nend\n");
    CHECK(source != SourceOf(game.Folder().Path()));
}

TEST_CASE("a game without its files gives a reason and no map")
{
    const test::Folder folder;
    const bake::Workers workers(2);
    bake::Progress progress;
    std::ostringstream file;
    CHECK_THROWS_AS(BakeMap(folder.Path(), workers, progress, file), files::FileError);
}

TEST_CASE("baking stops when somebody asks for it")
{
    const TinyGame game;
    const std::atomic<bool> stop = true;
    const bake::Workers workers(2, &stop);
    bake::Progress progress;
    std::ostringstream file;
    CHECK_THROWS_AS(BakeMap(game.Folder().Path(), workers, progress, file), bake::Stopped);
}
