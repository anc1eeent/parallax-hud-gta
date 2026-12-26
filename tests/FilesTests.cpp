#include "doctest/doctest.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "GameFiles.h"
#include "core/files/Archive.h"
#include "core/files/Bytes.h"
#include "core/files/Level.h"
#include "core/files/Model.h"
#include "core/files/Paths.h"
#include "core/files/TextTable.h"
#include "core/files/Textures.h"

using namespace parallax;
using namespace parallax::files;

namespace
{
    test::Data Text(std::string_view text)
    {
        test::DataWriter writer;
        writer.AddName(text, text.size());
        return writer.Get();
    }
}

TEST_CASE("a reader never goes past the end of its data")
{
    const test::Data data = test::DataWriter().Add(std::uint32_t{7}).Add(std::uint16_t{9}).Get();
    ByteReader reader(data);
    CHECK(reader.Read<std::uint32_t>() == 7);
    CHECK_THROWS_AS(reader.Read<std::uint32_t>(), FileError);
    CHECK(reader.Read<std::uint16_t>() == 9);
    CHECK(reader.Left() == 0);
    CHECK_THROWS_AS(reader.ReadMany<std::uint32_t>(0x7FFFFFFF), FileError);
}

TEST_CASE("an archive gives back the files that are in it")
{
    const test::Folder folder;
    const auto path = folder.Write("test.img", test::MakeArchive({{"House.DFF", Text("a house")}, {"empty.txd", {}},
                                                                 {"large.dat", test::Data(5000, std::byte{3})}}));
    const Archive archive(path);
    REQUIRE(archive.Entries().size() == 3);

    // Names are not case-sensitive, and files fill whole blocks.
    const Archive::Entry* house = archive.Find("HOUSE.dff");
    REQUIRE(house != nullptr);
    const std::vector<std::byte> data = archive.Read(*house);
    CHECK(data.size() == 2048);
    CHECK(static_cast<char>(data[2]) == 'h');
    REQUIRE(archive.Find("large.dat") != nullptr);
    CHECK(archive.Read(*archive.Find("large.dat"))[4999] == std::byte{3});
    CHECK(archive.Find("missing.dff") == nullptr);
}

TEST_CASE("damaged and missing archives are errors, not crashes")
{
    const test::Folder folder;
    CHECK_THROWS_AS(Archive(folder.Path() / "missing.img"), FileError);
    CHECK_THROWS_AS(Archive(folder.Write("other.img", "this is a text")), FileError);
    CHECK_THROWS_AS(Archive(folder.Write("short.img", test::DataWriter().AddName("VER2", 4).Add(1000).Get())), FileError);

    // A list that is right, with a file that isn't there anymore.
    test::Data cut = test::MakeArchive({{"house.dff", test::Data(9000)}});
    cut.resize(4096);
    const Archive archive(folder.Write("cut.img", cut));
    CHECK_THROWS_AS(archive.Read(*archive.Find("house.dff")), FileError);
}

TEST_CASE("text tables have sections, comments and rows that nobody understands")
{
    constexpr std::string_view kText = "# a comment\r\nobjs\r\n1, one, 2.5 # more\r\nbroken\r\nend\r\n"
                                       "inst\r\n7 , seven\r\nend\r\n";
    std::vector<std::string> found;
    const int damaged = ForEachRow(kText, [&](std::string_view section, const Row& row)
    {
        found.push_back(std::string(section) + ":" + std::to_string(row.Integer(0)) + row.Name(1));
    });
    CHECK(damaged == 1);
    CHECK(found == std::vector<std::string>{"objs:1one", "inst:7seven"});
}

TEST_CASE("definitions tell which model an object has and when it is there")
{
    Level level;
    ReadDefinitions("objs\n100, House, HouseTex, 299, 0\n101, tree, trees, 1, 100, 4\nend\n"
                    "tobj\n102, lights, lights, 100, 0, 20, 6\nend\n"
                    "anim\n103, mill, mills, wheel, 100, 0\nend\n"
                    "txdp\nhousetex, common\nend\n",
                    "Town", level);
    REQUIRE(level.objects.size() == 4);
    CHECK(level.objects[100].model == "house");
    CHECK(level.objects[100].textures == "housetex");
    CHECK(level.objects[100].group == "town");
    CHECK(level.objects[101].flags == 4);
    CHECK(level.objects[103].isAnimated);
    CHECK(level.textureParents["housetex"] == "common");

    REQUIRE(level.objects[102].hours);
    CHECK(level.objects[102].hours->Contain(23));
    CHECK(level.objects[102].hours->Contain(3));
    CHECK_FALSE(level.objects[102].hours->Contain(12));
}

TEST_CASE("the map shows what stands outside in daylight, and everything once")
{
    Level level;
    ReadDefinitions("objs\n1, house, t, 100, 0\n2, tree, t, 100, 0\nend\n"
                    "tobj\n3, lights, t, 100, 0, 20, 6\nend\n",
                    "town", level);
    ReadDefinitions("objs\n4, palm, t, 100, 0\nend\n", "vegepart", level);
    ReadPlacements("inst\n"
                   "1, house, 0, 10, 20, 5, 0, 0, 0, 1, -1\n"
                   "1, house, 0, 10, 20, 5, 0, 0, 0, 1, -1\n" // the same again
                   "2, tree, 3, 10, 20, 5, 0, 0, 0, 1, -1\n"  // inside of a house
                   "3, lights, 0, 10, 20, 5, 0, 0, 0, 1, -1\n"
                   "4, palm, 0, 30, 20, 5, 0, 0, 0, 1, -1\n"
                   "9, unknown, 0, 30, 20, 5, 0, 0, 0, 1, -1\n"
                   "end\n",
                   level);
    const std::string_view plants[] = {"vegepart"};
    const std::vector<Placement> placements = OutdoorPlacements(level, 12, plants);
    REQUIRE(placements.size() == 1);
    CHECK(placements[0].object == 1);
    CHECK(placements[0].position == Vec3{10.0f, 20.0f, 5.0f});
}

TEST_CASE("binary placements are read like the ones in a text")
{
    test::DataWriter file;
    file.AddName("bnry", 4).Add(1).Add(0).Add(0).Add(0).Add(0).Add(0).Add(0x4C);
    file.AddData(test::Data(0x4C - file.Get().size()));
    file.Add(1.0f).Add(2.0f).Add(3.0f).Add(0.0f).Add(0.0f).Add(0.0f).Add(1.0f).Add(42).Add(0).Add(-1);
    Level level;
    ReadBinaryPlacements(file.Get(), level);
    REQUIRE(level.placements.size() == 1);
    CHECK(level.placements[0].object == 42);
    CHECK(level.placements[0].position == Vec3{1.0f, 2.0f, 3.0f});
    CHECK_THROWS_AS(ReadBinaryPlacements(Text("something else, but long enough for a header"), level), FileError);
}

TEST_CASE("a model has triangles with textures")
{
    test::Shape shape;
    shape.textures = {"Wall", "Roof"};
    shape.AddQuad({0, 0, 0}, {4, 0, 0}, {4, 0, 3}, {0, 0, 3}, 0);
    shape.AddQuad({0, 0, 3}, {4, 0, 3}, {4, 5, 3}, {0, 5, 3}, 1);
    const test::Data file = test::MakeModel(shape, {100.0f, 0.0f, 0.0f});

    const Model model = ReadModel(file, ModelParts::AtTheOrigin);
    REQUIRE(model.triangles.size() == 4);
    REQUIRE(model.corners.size() == 8);
    CHECK(model.triangles[0].corners == std::array<std::uint32_t, 3>{0, 1, 2});
    CHECK(model.corners[2] == Vec3{4.0f, 0.0f, 3.0f});
    CHECK(model.coordinates[2].u == doctest::Approx(2.0f));
    CHECK(model.materials[model.triangles[0].material].texture == "wall");
    CHECK(model.materials[model.triangles[3].material].texture == "roof");
    CHECK_FALSE(model.materials[0].hasHoles);

    // Only objects with moving parts have them at the places that the file names.
    CHECK(ReadModel(file, ModelParts::InTheirPlaces).corners[2] == Vec3{104.0f, 0.0f, 3.0f});
}

TEST_CASE("every way to cut a model short is an error or a smaller model")
{
    test::Shape shape;
    shape.textures = {"wall"};
    shape.AddBox({0, 0, 0}, {4, 4, 4}, 0);
    const test::Data file = test::MakeModel(shape);
    for (std::size_t length = 0; length < file.size(); length += 7)
    {
        std::size_t triangles = 0;
        try
        {
            triangles = ReadModel(Bytes(file).first(length), ModelParts::InTheirPlaces).triangles.size();
        }
        catch (const FileError&)
        {
        }
        CHECK(triangles == 0);
    }

    // A corner that doesn't exist.
    shape.faces[0].corners[1] = 5000;
    CHECK_THROWS_AS(ReadModel(test::MakeModel(shape), ModelParts::AtTheOrigin), FileError);
}

TEST_CASE("textures are known by their average color and their holes")
{
    const test::Data file = test::MakeTextures({{"Grass", 8, 0xFF20C040, false}, {"fence", 4, 0xFF808080, true}});
    const std::vector<TextureSummary> summaries = SummarizeTextures(file);
    REQUIRE(summaries.size() == 2);
    CHECK(summaries[0].name == "grass");
    CHECK(summaries[0].red == doctest::Approx(0x20));
    CHECK(summaries[0].green == doctest::Approx(0xC0));
    CHECK(summaries[0].blue == doctest::Approx(0x40));
    CHECK(summaries[0].opacity == doctest::Approx(1.0f));
    CHECK(summaries[1].opacity == doctest::Approx(0.5f));

    const std::vector<OpacityPicture> pictures = ReadOpacity(file);
    REQUIRE(pictures.size() == 2);
    REQUIRE(pictures[1].values.size() == 16);
    CHECK(pictures[1].values[0] == 255);
    CHECK(pictures[1].values[1] == 0);
    CHECK_THROWS_AS(SummarizeTextures(Text("no textures at all")), FileError);
}

TEST_CASE("the road network knows the directions of its lanes")
{
    const std::vector<Vec3> nodes{{0, 0, 10}, {50, 0, 10}, {100, 0, 12.5f}};
    const std::uint16_t square = test::SquareOf(nodes[0]);
    std::vector<std::vector<std::byte>> squares(kPathSquares);
    squares[square] = test::MakeRoads(square, nodes, 2, 0);
    const RoadNetwork network = ReadRoadNetwork(squares);
    REQUIRE(network.nodes.size() == 3);
    REQUIRE(network.links.size() == 2);
    CHECK(network.nodes[2].position == nodes[2]);
    CHECK(network.links[0].first == 0);
    CHECK(network.links[0].second == 1);
    CHECK(network.links[0].forth == 2);
    CHECK(network.links[0].back == 0);
    CHECK_FALSE(network.links[0].twoWay);

    // A damaged square is left out, the others stay.
    squares[square == 0 ? 1 : 0] = Text("damaged");
    CHECK(ReadRoadNetwork(squares).links.size() == 2);
}

TEST_CASE("water has shapes with three or four corners, and tracks have points")
{
    const std::vector<WaterShape> water =
        ReadWater("processed\n"
                  "-100 -100 0 0 0 0 0 100 -100 0 0 0 0 0 -100 100 0 0 0 0 0 100 100 0 0 0 0 0 1\n"
                  "0 0 5 0 0 0 0 10 0 5 0 0 0 0 0 10 5 0 0 0 0 1\n");
    REQUIRE(water.size() == 2);
    CHECK(water[0].corners.size() == 4);
    CHECK(water[1].corners.size() == 3);
    CHECK(water[1].corners[1] == Vec3{10.0f, 0.0f, 5.0f});

    const std::vector<Vec3> track = ReadTrack("2\n1.5 2.5 3.5 0\n4 5 6 1\n");
    REQUIRE(track.size() == 2);
    CHECK(track[0] == Vec3{1.5f, 2.5f, 3.5f});
}
