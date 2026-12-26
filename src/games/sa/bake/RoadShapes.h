// Turns the lines of the roads into areas, and the areas into triangles that lie on the ground.
//
// Roads that meet at the same height become one shape, so a junction has no seams. What passes above another road lies on
// a sheet of its own.

#pragma once

#include <vector>

#include "core/bake/PointIndex.h"
#include "core/bake/Polygons.h"
#include "core/bake/Simplify.h"
#include "core/bake/Workers.h"
#include "games/sa/bake/RoadLines.h"
#include "games/sa/bake/SurfaceFinder.h"

namespace parallax::sa::baker
{
    using bake::Shape;

    // All roads of one kind that lie on one sheet.
    struct RoadSheet
    {
        RoadKind kind = RoadKind::Road;
        int level = 0;
        std::vector<bake::Area> areas; // one for each square of the map that has some
        bake::PointIndex points; // of its lines, for the heights
        std::vector<Shape> triangles;
        std::vector<Shape> edge; // the darker line around a highway
    };

    struct RoadShapes
    {
        std::vector<RoadSheet> sheets;
        // Wider roads for the view of the whole state.
        std::vector<Shape> farRoads;
        std::vector<Shape> farHighways;
        // 1 for every square meter of the map that a road covers.
        Mask mask;
    };

    // `ground` comes from MakeGroundFinder. Also gives the lines their sheets, and highways a softer end where they go on
    // as ordinary roads.
    RoadShapes MakeRoadShapes(std::vector<RoadLine>& lines, const SurfaceFinder& ground, const Workers& workers);
}
