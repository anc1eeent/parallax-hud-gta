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
    inline constexpr float kFarthest = 10800.0f; // shows the whole map
    // The map ends this far from its middle, on each side.
    inline constexpr float kEdge = 3000.0f;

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

    // A place on the screen: x goes from -1 at the left to 1 at the right, y from -1 at the bottom to 1 at the top.
    struct ScreenPoint
    {
        float x = 0.0f;
        float y = 0.0f;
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

        // Zooming multiplies the distance, so every step feels the same from any height. Above zero goes away. What
        // the cursor points at stays under the cursor. `aspect` is the width of the screen divided by its height.
        void Zoom(float amount, ScreenPoint cursor, float aspect, const Heights& heights);
        // Moves along the screen, however the map is turned.
        void Pan(float right, float up);
        // The flat view always has north at the top.
        void Turn(float angle);

        // Holds a place of the map under the cursor. Call every frame while the player drags the map, then
        // Release(): the map glides on for a moment, as fast as it was dragged.
        void Drag(const Vector& place, ScreenPoint cursor, float seconds, float aspect, const Heights& heights);
        void Release();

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
        // Unwinds full turns, so that the map turns to the north the short way.
        void FaceNorth();
        void MoveTarget(float x, float y);

        View target_;
        View current_;
        float ground_ = 0.0f;
        bool flat_ = false;
        // Of the map while it is dragged, in meters per second.
        float dragSpeedX_ = 0.0f;
        float dragSpeedY_ = 0.0f;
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

    // The same with the camera `climb` meters above its place, whatever stands there.
    Camera MakeCamera(const View& view, float ground, float aspect, float climb);

    // How far the camera has to climb to stay above the obstacles at its place.
    float ClimbOver(const View& view, float ground, const Heights& heights);

    // A point as the screen shows it: x and y are between -w and w while it is in view.
    std::array<float, 4> Project(const Camera& camera, float x, float y, float z);

    // Where the line of sight through a point of the screen reaches a height.
    Vector PointAtHeight(const Camera& camera, ScreenPoint point, float height);

    // The place on the ground that a point of the screen shows. Buildings don't count: behind a tower it is the
    // ground that the tower hides.
    Vector PickGround(const Camera& camera, ScreenPoint point, const HeightGrid& ground);

    // False if a box is out of view.
    bool InView(const Camera& camera, const float (&low)[3], const float (&high)[3]);
}
