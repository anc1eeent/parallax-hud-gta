// The index of the map, after GTA 6's: a column of icons at the left, one for each section. It opens into lists of
// everything on the map: the kinds of places in a section, then the places, the nearest first. While it is open, the
// map shows only what the list is about.
//
//             Open, close    Up and down in a list    Into a list, out of it    Choose a place
//   Keyboard  Tab            arrows                   arrows, Enter, Backspace  Enter
//   Mouse     click          wheel                    click                     click, once more for the waypoint
//   Gamepad   D-pad          D-pad                    D-pad, Triangle           Cross

#pragma once

#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "core/render/Geometry.h"
#include "core/render/Painter.h"
#include "games/sa/map/Blips.h"
#include "games/sa/map/Districts.h"

namespace parallax::sa
{
    class MapIndex
    {
    public:
        // Sorts the marks into lists. They have to stay where they are until the next call. The player's place
        // decides which ones are the nearest. Call when the map opens.
        void Fill(std::span<const blips::Blip> blips, const Districts& districts, float playerX, float playerY);

        bool IsOpen() const
        {
            return level_ != Level::Closed;
        }

        // True if the map should show this mark.
        bool Shows(const blips::Blip& blip) const;

        // The place that is highlighted, for the map to go there. Null on a section or a kind of places.
        const blips::Blip* Place() const;

        void Close()
        {
            level_ = Level::Closed;
        }

        // Each of these returns true if it did something.
        bool Open();
        bool Move(int step); // down for a positive number
        bool Enter();        // into the highlighted section or kind of places
        bool Back();         // to the list before, and closes the index after the first one

        // The part of the canvas that the index covers: the column of icons, or the whole left side when it is open.
        render::Rect Area() const;

        // True if the mouse is over the index instead of the map. All points are on the canvas.
        bool Covers(render::Vec2 point) const;
        void Point(std::optional<render::Vec2> mouse); // marks what the mouse is over
        enum class Click
        {
            Nothing,
            Changed,
            Chosen, // the place that was highlighted already
        };
        Click ClickAt(render::Vec2 point);
        void Scroll(int rows);

        // How far the lists cover the map, and the bar at its top: from 0 to 1 while they open.
        float Opened() const
        {
            return opened_;
        }
        static constexpr float kPanelWidth = 544.0f;

        // Call once per frame; `seconds` is the time since the last one.
        void Draw(render::Painter& painter, float seconds);

    private:
        enum class Level
        {
            Closed,
            Sections,
            Kinds,
            Places,
        };

        struct Entry
        {
            const blips::Blip* blip;
            std::string district;
        };

        // All marks with the same sign and name.
        struct Kind
        {
            std::vector<Entry> places; // the nearest first
        };

        struct Chapter
        {
            blips::Section section;
            std::vector<Kind> kinds;
        };

        // A row of the list on the screen.
        struct Row
        {
            const blips::Blip* blip;
            std::string_view label;
            bool leadsOn; // to another list
        };

        const Chapter* Current() const;
        const Kind* CurrentKind() const;
        std::size_t RowCount() const;
        Row GetRow(std::size_t index) const;
        std::size_t& Highlighted();
        void KeepVisible();
        std::size_t VisibleRows() const;
        render::Rect IconArea(std::size_t chapter) const;
        render::Rect RowArea(std::size_t row) const;

        void DrawColumn(render::Painter& painter) const;
        void DrawLists(render::Painter& painter) const;

        std::vector<Chapter> chapters_; // only those with something in them
        Level level_ = Level::Closed;
        std::size_t chapter_ = 0;
        std::size_t kind_ = 0;
        std::size_t place_ = 0;
        std::size_t first_ = 0; // the first row on the screen
        blips::Section lastSection_ = blips::Section::Missions; // to open the index where it was closed
        std::optional<render::Vec2> mouse_;
        float opened_ = 0.0f;
        float canvasHeight_ = 1080.0f;
    };
}
