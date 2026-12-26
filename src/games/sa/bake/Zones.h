// Divides the land into zones with one flat color each: towns, meadows, forests, sand, rock.
//
// The game has thousands of textures for its ground. The map of GTA 6 is drawn from shapes, not from a picture, so every
// place gets one of twelve zones, zones too small to be a shape of their own disappear, and the borders become smooth
// curves.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "core/bake/Workers.h"
#include "games/sa/bake/Ground.h"
#include "games/sa/bake/Parts.h"
#include "games/sa/bake/World.h"

namespace parallax::sa::baker
{
    enum class Zone : std::uint8_t
    {
        City,
        Lot, // car parks and yards with tarmac
        Yard, // railway yards
        Green,
        Forest,
        Dry, // yellow grass
        Desert,
        Sand,
        Earth,
        Rock,
        RedRock,
        Field,
        Count,
    };
    inline constexpr std::size_t kZoneCount = static_cast<std::size_t>(Zone::Count);

    // How much of the ground is under the crowns of trees, 0 to 1, for squares of four meters. The map shows no trees, but
    // it shows forests.
    Grid<float> FindTreeCover(const files::Level& level, const files::Archives& archives, const Workers& workers);

    // How strongly every place belongs to each zone, 0 to 254. The strongest one wins, so the borders are where two are
    // equal.
    struct ZoneFields
    {
        Window window;                                           // of the map, in pixels
        int cell = 1;                                            // the side of a pixel, in meters
        Grid<std::uint8_t> zones;                                // the strongest Zone
        std::array<Grid<std::uint8_t>, kZoneCount> strengths;    // empty for zones that are not in the window
    };

    class ZoneMap
    {
    public:
        // The pictures for the view of the whole state have pixels of this many meters.
        static constexpr int kFarCell = 2;

        // `roads` is 1 for every square meter with a road.
        ZoneMap(const World& world, const Ground& ground, const Parts& parts, const Mask& roads,
                const Grid<float>& trees, const Workers& workers);

        // All windows are in meters. Their sides lie at even numbers.
        ZoneFields FieldsIn(const Window& window) const;

        // The same for the view of the whole state: only the large shapes, with calm borders.
        ZoneFields FarFieldsIn(const Window& window) const;

        // Whether a place is land, 0 to 254, with a smooth coast where it is above 127. Docks and canals keep their
        // straight sides.
        Grid<std::uint8_t> LandIn(const Window& window) const;

        // How much of a town is around a place, 0 to 1.
        float TownAt(float x, float y) const;
        Grid<float> TownIn(const Window& window) const;

        // The strongest zone at a place, for the view of the whole state.
        Zone FarZoneAt(const Vec3& place) const;

        const Grid<std::uint8_t>& Labels() const // a Zone for each square meter
        {
            return labels_;
        }

        // Makes room for other things. FieldsIn and Labels can't be used after this.
        void ForgetLabels()
        {
            labels_ = {};
        }

    private:
        const Ground* ground_;
        Grid<float> town_;     // for squares of eight meters
        Grid<float> quays_;    // for squares of four meters: where the coast keeps its straight sides
        Grid<float> sand_;     // for squares of eight meters: how sandy the coast is there
        Grid<float> softLand_; // for squares of four meters: the coast of beaches
        Grid<std::uint8_t> labels_;
        Grid<std::uint8_t> farLabels_; // for squares of kFarCell
    };
}
