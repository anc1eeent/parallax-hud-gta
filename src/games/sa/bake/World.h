// The visible world of San Andreas as triangles: all houses, streets and hills that one sees from above at noon.

#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "core/Vec3.h"
#include "core/bake/Grid.h"
#include "core/bake/Raster.h"
#include "core/bake/Workers.h"
#include "core/files/Level.h"
#include "core/files/Model.h"
#include "games/sa/bake/SurfaceNames.h"

namespace parallax::sa::baker
{
    using bake::Grid;
    using bake::kMapSide;
    using bake::kMapStart;
    using bake::Mask;
    using bake::PixelOf;
    using bake::Window;
    using bake::Workers;

    // Brings the points of a model to their place in the world. The game stores how to turn the world into the space of the
    // object, so the way back is the opposite turn.
    class Place
    {
    public:
        explicit Place(const files::Placement& placement);

        Vec3 operator()(const Vec3& point) const
        {
            return Vec3{Dot(rows_[0], point), Dot(rows_[1], point), Dot(rows_[2], point)} + offset_;
        }

    private:
        Vec3 rows_[3];
        Vec3 offset_;
    };

    struct WorldTexture
    {
        std::string name;
        Surface surface = Surface::Wall;
        bool hasHoles = false;
        // The average color, 0 to 255, and how solid the texture is, 0 to 1.
        float red = 128.0f;
        float green = 128.0f;
        float blue = 128.0f;
        float opacity = 1.0f;
    };

    struct WorldObject
    {
        std::string name; // of its model
        std::uint32_t model = 0; // see World::coordinates
        std::uint32_t firstFace = 0;
        std::uint32_t faceCount = 0;
    };

    using Corners = std::array<std::uint32_t, 3>;

    // The three corners of a face, and what follows from them.
    struct Triangle
    {
        Vec3 a;
        Vec3 b;
        Vec3 c;

        Vec3 Middle() const
        {
            return (a + b + c) * (1.0f / 3.0f);
        }

        // Its direction, as long as twice the area.
        Vec3 Across() const
        {
            return Cross(b - a, c - a);
        }
    };

    struct World
    {
        std::vector<Vec3> corners;
        std::vector<Corners> faces;
        std::vector<std::uint16_t> textureOf; // of each face
        std::vector<std::uint16_t> objectOf;
        std::vector<WorldTexture> textures;
        std::vector<WorldObject> objects;
        // Where the corners of a model lie on its textures, three for each triangle. Only for the models with a pattern
        // of bars; empty for the others.
        std::vector<std::vector<files::TextureCoordinate>> coordinates;

        Triangle At(std::uint32_t face) const
        {
            const auto& [a, b, c] = faces[face];
            return {corners[a], corners[b], corners[c]};
        }

        const WorldTexture& TextureAt(std::uint32_t face) const
        {
            return textures[textureOf[face]];
        }
    };

    // Throws files::FileError if there is nothing to show. Models and textures that are missing or damaged are left out
    // with a warning in the log.
    World LoadWorld(const files::Level& level, const files::Archives& archives, const Workers& workers);
}
