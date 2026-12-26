// A point or a direction in the world of a game: x to the east, y to the north, z up. Meters.

#pragma once

#include <cmath>

namespace parallax
{
    struct Vec3
    {
        float x = 0.0f;
        float y = 0.0f;
        float z = 0.0f;

        friend constexpr Vec3 operator+(const Vec3& a, const Vec3& b)
        {
            return {a.x + b.x, a.y + b.y, a.z + b.z};
        }

        friend constexpr Vec3 operator-(const Vec3& a, const Vec3& b)
        {
            return {a.x - b.x, a.y - b.y, a.z - b.z};
        }

        friend constexpr Vec3 operator*(const Vec3& a, float factor)
        {
            return {a.x * factor, a.y * factor, a.z * factor};
        }

        friend constexpr bool operator==(const Vec3&, const Vec3&) = default;
    };

    constexpr float Dot(const Vec3& a, const Vec3& b)
    {
        return a.x * b.x + a.y * b.y + a.z * b.z;
    }

    constexpr Vec3 Cross(const Vec3& a, const Vec3& b)
    {
        return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
    }

    inline float Length(const Vec3& a)
    {
        return std::sqrt(Dot(a, a));
    }

    // The distance as the map shows it, without heights.
    inline float FlatDistance(const Vec3& a, const Vec3& b)
    {
        return std::hypot(a.x - b.x, a.y - b.y);
    }

    // How an object is turned.
    struct Quaternion
    {
        float x = 0.0f;
        float y = 0.0f;
        float z = 0.0f;
        float w = 1.0f;
    };
}
