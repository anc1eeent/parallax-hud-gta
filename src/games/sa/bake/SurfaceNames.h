// What the surfaces of San Andreas are: grass, rock, a wall or a road. The game doesn't say it for its visible models,
// but the names of its textures do.

#pragma once

#include <cstdint>
#include <string_view>

namespace parallax::sa::baker
{
    enum class Surface : std::uint8_t
    {
        Tarmac,
        Pavement,
        Grass,
        Dirt,
        Sand,
        Rock,
        Roof,
        Wall,
        Water,
        Rail,
        Nothing, // fences, leaves, shadows: things that the map leaves out
        Crop,
    };

    // The surface of a texture. A name that says nothing is a wall, because most textures are.
    Surface SurfaceOf(std::string_view texture);

    // The textures of bridges, pylons, cranes and masts: bars with holes between them. The map keeps their pattern.
    bool IsPatternOfBars(std::string_view texture);

    constexpr bool IsNatural(Surface surface)
    {
        return surface == Surface::Grass || surface == Surface::Dirt || surface == Surface::Sand ||
               surface == Surface::Rock || surface == Surface::Crop;
    }
}
