// The camera of the small map in the corner of the screen. It flies behind the player, who stays in the lower part of the
// picture, so that most of it shows what lies ahead. The faster the player goes, the farther it sees.
//
// Only mathematics: nothing here depends on a game or on Direct3D.

#pragma once

#include "core/map/Camera.h"
#include "core/map/HeightGrid.h"

namespace parallax::map
{
    enum class Travel
    {
        OnFoot,
        Driving,
        Flying,
    };

    struct Followed
    {
        Vector place{};
        float turn = 0.0f;  // what is up on the small map: radians, clockwise from the north
        float speed = 0.0f; // meters per second
        Travel travel = Travel::OnFoot;
    };

    class FollowMotion
    {
    public:
        // The next update cuts to the player instead of flying there.
        void Reset()
        {
            fresh_ = true;
        }

        // Call once per frame. A jump over a long way, as after a door or a loaded game, is a cut too.
        void Update(const Followed& player, float seconds, const Heights& heights);

        // `aspect` is the width of the small map divided by its height.
        Camera MakeCamera(float aspect) const;

        const View& Current() const
        {
            return view_;
        }

        // Where the player is drawn, from the ground up: in an aircraft it is the ground below.
        float Ground() const
        {
            return ground_;
        }

    private:
        View view_;
        Vector place_{};
        float ground_ = 0.0f;
        float climb_ = 0.0f; // over what stands at the place of the camera
        bool fresh_ = true;
    };
}
