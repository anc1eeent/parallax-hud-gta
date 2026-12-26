#include "games/sa/bake/Shading.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace parallax::sa::baker
{
    float Relief(float light)
    {
        float value = 1.0f + (light - 1.0f) * 0.46f;
        value = value < 0.88f ? 0.88f - (0.88f - value) * 0.55f : value;
        return std::clamp(value, 0.75f, 1.09f);
    }

    std::array<std::uint32_t, 3> ShadeStructure(const Shape& triangle, const Paint& paint, const Ground& ground,
                                                bool darkerBelow)
    {
        Vec3 normal = Cross(triangle[1] - triangle[0], triangle[2] - triangle[0]);
        normal = normal * (1.0f / (Length(normal) + 1e-9f));
        if (normal.z < -0.05f)
        {
            normal = normal * -1.0f;
        }
        // From a wall to a roof there is a soft step.
        const float t = std::clamp((std::fabs(normal.z) - 0.30f) / 0.35f, 0.0f, 1.0f);
        const float top = t * t * (3.0f - 2.0f * t);
        const float towardsSun = (normal.x * kSunX + normal.y * kSunY) / std::max(std::hypot(normal.x, normal.y), 1e-4f);
        const float wallLight = 0.83f + 0.155f * (towardsSun + 1.0f);
        const float topLight = 0.90f + 0.10f * std::clamp(Dot(normal, kLight) / kLight.z, 0.0f, 1.12f);
        const Color color = Mix(paint.wall * wallLight, paint.top * topLight, top);

        std::array<std::uint32_t, 3> colors{};
        for (std::size_t i = 0; i < colors.size(); ++i)
        {
            float light = 1.0f;
            if (darkerBelow)
            {
                constexpr float kReach = 16.0f; // meters above the ground
                const float height = std::clamp((triangle[i].z - ground.HeightAt(triangle[i])) / kReach, 0.0f, 1.0f);
                const float shade = 0.20f * (1.0f - std::pow(height, 0.7f));
                light = 1.0f - shade * (1.0f - 0.75f * top);
            }
            colors[i] = PackColor(color * light);
        }
        return colors;
    }
}
