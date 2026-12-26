// The game's marks on the map. An icon has the same size at every zoom, so the map decides which ones have
// room: where they would lie on each other, the less important ones become small squares, as in GTA 6, and
// grow into icons when the camera comes closer.

#pragma once

#include <cstddef>
#include <functional>
#include <optional>
#include <span>
#include <vector>

#include "core/map/HeightGrid.h"
#include "core/render/Geometry.h"
#include "core/render/Painter.h"
#include "games/sa/map/Blips.h"
#include "games/sa/map/Projection.h"

namespace parallax::sa
{
    class MapMarks
    {
    public:
        // Reads the marks of the game. Call when the map opens.
        void Read(const map::HeightGrid& ground);

        std::span<const blips::Blip> All() const
        {
            return blips_;
        }

        // Hides every mark that `shown` is false for. The others get their room.
        void Filter(const std::function<bool(const blips::Blip&)>& shown);

        // Points at a mark whatever the cursor does; null ends it.
        void Choose(const blips::Blip* blip)
        {
            chosen_ = blip;
        }

        // Finds the marks on the screen, and the one that the cursor points at; no cursor if it points at something
        // else. Call once per frame; `seconds` is the time since the last one.
        void Update(const Projection& projection, std::optional<render::Vec2> cursor, float seconds);

        // A mark on the screen.
        struct Target
        {
            const blips::Blip* blip;
            render::Vec2 center; // of its icon
        };
        std::optional<Target> Pointed() const;

        // The mark at a place, if the map shows one there.
        std::optional<Target> At(float x, float y) const;

        // Adds the parts of the canvas that icons cover. Small squares don't count.
        void AddAreas(std::vector<render::Rect>& areas) const;

        // `still`: see map_icons::Draw.
        void Draw(render::Painter& painter, bool still) const;

    private:
        struct Mark
        {
            float apart = 0.0f; // meters to the nearest mark that is more important
            int aside = 0;      // marks at the same place stand in a row: how many come before this one
            bool shown = true;
            bool icon = false;     // or a small square
            float grown = 0.0f;    // on its way from a small square, 0, to an icon, 1
            float opacity = 0.0f;
        };

        struct Placed
        {
            std::size_t index = 0; // of the blip
            render::Vec2 place;
        };

        void FindRoom();
        Target TargetOf(const Placed& placed, float size) const;
        std::optional<std::size_t> FindPointed(render::Vec2 cursor) const;

        std::vector<blips::Blip> blips_;
        std::vector<Mark> marks_; // for every blip
        bool fresh_ = true;       // nothing has been shown yet
        bool filtered_ = false;   // some are hidden
        std::vector<Placed> placed_; // from the back to the front
        std::optional<std::size_t> pointed_; // in placed_
        const blips::Blip* chosen_ = nullptr;
    };
}
