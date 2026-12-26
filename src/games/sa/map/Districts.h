// The counties, cities and districts of San Andreas: what they are called and where they are.
//
// The game keeps them as rectangles that lie on each other. A place belongs to the smallest one, and a district
// can have several with the same name.

#pragma once

#include <span>
#include <string>
#include <vector>

#include "core/map/HeightGrid.h"
#include "core/map/Outline.h"

namespace parallax::sa
{
    // A rectangle on the map, in meters.
    struct Area
    {
        float left = 0.0f;
        float bottom = 0.0f;
        float right = 0.0f;
        float top = 0.0f;

        bool Contains(float x, float y) const
        {
            return x >= left && x <= right && y >= bottom && y <= top;
        }

        float Size() const
        {
            return (right - left) * (top - bottom);
        }
    };

    struct District
    {
        enum class Kind
        {
            State, // all of the map
            County, // or a city
            Land,
            Water,
        };

        std::string name; // in the game's language
        std::vector<Area> areas;
        Kind kind = Kind::Land;
        float size = 0.0f; // square meters
        // The place that is the farthest from its borders, for its name.
        float middleX = 0.0f;
        float middleY = 0.0f;
    };

    class Districts
    {
    public:
        // Reads them from the game. Call when the map opens: the language may have changed.
        void Read(const map::HeightGrid& ground);

        std::span<const District> All() const
        {
            return districts_;
        }

        // The district at a place. Over the open sea it is the whole state. Null only if the game has none at all.
        const District* At(float x, float y) const;
        // The city or the county that this place lies in.
        const District* CountyAt(float x, float y) const;

        // The name of the district.
        std::string NameAt(float x, float y) const;

        // The lines around a district, without the parts that belong to smaller ones. A county keeps all of its land.
        std::vector<std::vector<map::GroundPoint>> BordersOf(const District& district) const;

    private:
        // An area, and the district that it belongs to.
        struct Piece
        {
            Area area;
            std::size_t district = 0;
        };

        void FindMiddles(const map::HeightGrid& ground);

        std::vector<District> districts_;
        std::vector<Piece> pieces_; // from the smallest to the largest
    };
}
