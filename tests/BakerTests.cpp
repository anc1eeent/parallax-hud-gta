#include "doctest/doctest.h"

#include "games/sa/bake/SurfaceNames.h"

using namespace parallax::sa::baker;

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
