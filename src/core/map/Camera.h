// The camera of the 3D map: it looks at a place on the ground from a distance. The closer it comes, the more
// it tilts, so the flat view of the whole state turns into the 3D view of a street by itself.
//
// Only mathematics: nothing here depends on a game or on Direct3D. Distances are in meters, angles in radians.

#pragma once

#include <array>

#include "core/map/HeightGrid.h"

namespace parallax::map
{
    // The angle of view from the bottom of the screen to its top.
    inline constexpr float kFieldOfView = 35.0f * 3.14159265f / 180.0f;
    inline constexpr float kNearest = 280.0f;
    inline constexpr float kFarthest = 9600.0f;

    struct View
    {
        float x = 0.0f;
        float y = 0.0f;
        float distance = kFarthest;
        float turn = 0.0f;
        float tilt = 0.0f;
    };

    struct Vector
    {
        float x, y, z;
    };

    // Where the camera looks, and how it gets there. The player's keys move the target; the view on the screen
    // follows it smoothly.
    class CameraMotion
    {
    public:
        // Cuts to a place, seen with north at the top.
        void JumpTo(float x, float y, float distance, const Heights& heights);
        // Flies to a place, and turns north to the top.
        void FlyTo(float x, float y, float distance);

        // Zooming multiplies the distance, so every step feels the same from any height. Above zero goes away.
        void Zoom(float amount);
        // Moves along the screen, however the map is turned.
        void Pan(float right, float up);
        void Turn(float angle);

        // Flat: straight from above at any distance.
        void SetFlat(bool flat);
        bool IsFlat() const
        {
            return flat_;
        }

        // Call once per frame. The pace is the same at any frame rate.
        void Update(float seconds, const Heights& heights);

        // What the screen shows now.
        const View& Current() const
        {
            return current_;
        }

        // Where the camera is going.
        const View& Target() const
        {
            return target_;
        }

        // The height of the place that the camera looks at.
        float Ground() const
        {
            return ground_;
        }

    private:
        View target_;
        View current_;
        float ground_ = 0.0f;
        bool flat_ = false;
    };

    // A side of the space that the camera sees: a point is on the inner side when x*X + y*Y + z*Z + w >= 0.
    struct Plane
    {
        float x, y, z, w;
    };

    // Row by row, for vectors written as rows, as in Direct3D.
    using Matrix = std::array<float, 16>;

    struct Camera
    {
        Vector eye;
        Vector right;
        Vector up;
        Vector forward;
        float distance = 0.0f;
        Matrix view;
        Matrix projection;
        Matrix combined; // view * projection
        std::array<Plane, 6> sides;
    };

    // `ground` is the height of the place that the camera looks at, `aspect` the width of the screen divided by
    // its height. The camera stays above the obstacles.
    Camera MakeCamera(const View& view, float ground, float aspect, const Heights& heights);

    // A point as the screen shows it: x and y are between -w and w while it is in view.
    std::array<float, 4> Project(const Camera& camera, float x, float y, float z);

    // False if a box is out of view.
    bool InView(const Camera& camera, const float (&low)[3], const float (&high)[3]);
}
