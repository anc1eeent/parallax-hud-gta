// The light on the map. The sun stands in the west-northwest, as on the map of GTA 6, and never moves.

#pragma once

#include <array>
#include <cstdint>

#include "core/bake/Simplify.h"
#include "games/sa/bake/Ground.h"
#include "games/sa/bake/Palette.h"

namespace parallax::sa::baker
{
    using bake::Shape;

    // Where the sun is, seen from above, and the direction of its light on level things. Both have the length 1.
    inline constexpr float kSunX = -0.92847669f;
    inline constexpr float kSunY = 0.37139068f;
    inline constexpr Vec3 kLight{-0.57773917f, 0.23109567f, 0.78282325f};

    // How bright a slope is on the map, for a slope that gets this much light compared with level ground. It is less than
    // in the real world, so hills have a shape and the colors stay clear.
    float Relief(float light);

    // The colors of the corners of a house or a bridge: lighter on top and towards the sun. With `darkerBelow`, walls get
    // darker near the ground.
    std::array<std::uint32_t, 3> ShadeStructure(const Shape& triangle, const Paint& paint, const Ground& ground,
                                                bool darkerBelow);
}
