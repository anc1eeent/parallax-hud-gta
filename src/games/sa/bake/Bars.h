// Bridges, pylons, cranes and masts: thin bars that the game draws as pictures with holes. They keep that pattern, so the
// bars stay bars.

#pragma once

#include "core/bake/SceneBuilder.h"
#include "core/bake/SceneWriter.h"
#include "core/files/Level.h"
#include "games/sa/bake/Ground.h"
#include "games/sa/bake/Parts.h"
#include "games/sa/bake/World.h"

namespace parallax::sa::baker
{
    // The few parts of these objects that are solid go into the scene.
    bake::Bars MakeBars(const World& world, const Ground& ground, const Parts& parts, const files::Level& level,
                        const files::Archives& archives, const Workers& workers, bake::SceneBuilder& scene);
}
