// The models of the game (.dff): triangles, and the name of the texture on each of them.

#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "core/Vec3.h"
#include "core/files/Bytes.h"

namespace parallax::files
{
    struct TextureCoordinate
    {
        float u = 0.0f;
        float v = 0.0f;
    };

    struct ModelTriangle
    {
        std::array<std::uint32_t, 3> corners;
        std::uint32_t material;
    };

    struct Material
    {
        std::string texture; // empty for a plain color
        bool hasHoles = false; // the texture has a second one, a mask that says where it is solid
    };

    struct Model
    {
        std::vector<Vec3> corners;
        std::vector<TextureCoordinate> coordinates; // one for each corner
        std::vector<ModelTriangle> triangles;
        std::vector<Material> materials;
    };

    // The file says where each part of a model belongs. The game only listens to that for objects whose parts move; in all
    // others every part lies at the place of the whole object.
    enum class ModelParts
    {
        AtTheOrigin,
        InTheirPlaces,
    };

    // Throws FileError if the file is damaged.
    Model ReadModel(Bytes data, ModelParts parts);
}
