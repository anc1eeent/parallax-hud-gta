// The names on the map: counties and cities from afar, districts from nearby.
//
// Letters have the same size at every zoom, so there is room for more names the closer the camera is. Names never
// lie on each other, on icons or on the texts around the map. The larger district goes first, and a name that has
// to make way for an icon first tries to step aside.

#pragma once

#include <span>
#include <string>
#include <vector>

#include "core/map/HeightGrid.h"
#include "core/render/Geometry.h"
#include "core/render/Painter.h"
#include "games/sa/map/Districts.h"
#include "games/sa/map/Fog.h"
#include "games/sa/map/Projection.h"

namespace parallax::sa
{
    // From this distance of the camera on, in meters, the map shows counties instead of districts.
    inline constexpr float kCountiesFrom = 4000.0f;

    class MapNames
    {
    public:
        // Call when the map opens. The districts have to stay where they are until the next call. Districts in the fog
        // have no names.
        void Read(std::span<const District> districts, const map::HeightGrid& ground, const Fog& fog);

        // Finds out which names have room. `taken` are parts of the canvas that they must not cover. Call once per
        // frame; `seconds` is the time since the last one.
        void Update(const Projection& projection, const render::Painter& painter, std::span<const render::Rect> taken,
                    float seconds);

        void Draw(render::Painter& painter) const;

    private:
        struct Name
        {
            const District* district;
            std::string text;
            float height = 0.0f; // of the place above the sea
            render::Vec2 half;   // half of the size of the text
            bool shown = false;
            float opacity = 0.0f;
            int slot = 0;         // where it steps aside to: see MapNames.cpp
            float aside = 0.0f;   // how far it is from its place now
            render::Vec2 center;
        };

        std::vector<Name> names_; // the most important ones first
        float scale_ = 0.0f;      // of the canvas that the texts were measured for
        bool fresh_ = true;       // nothing has been shown yet
    };
}
