#include "games/sa/map/Districts.h"

#include <plugin.h>
#include <CText.h>
#include <CTheZones.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string_view>
#include <utility>

#include "games/sa/Localization.h"

namespace parallax::sa
{
    namespace
    {
        // A rectangle in the game's memory. plugin-sdk has a CZone too, but its size is wrong.
        struct GameZone
        {
            char label[8];
            char textKey[8]; // not terminated if it has eight letters
            std::int16_t x1, y1, z1;
            std::int16_t x2, y2, z2;
            std::int16_t info;
            std::uint8_t type;
            std::uint8_t level;
        };
        static_assert(sizeof(GameZone) == 0x20);

        // plugin-sdk calls them "info zones". They are the ones that have names; the game itself says "navigation".
        std::span<const GameZone> GameZones()
        {
            return {reinterpret_cast<const GameZone*>(CTheZones::ZoneInfoArray),
                    static_cast<std::size_t>(std::max<short>(CTheZones::TotalNumberOfInfoZones, 0))};
        }

        // The smallest county has 2.7 square kilometers, the largest district has 1.2.
        constexpr float kSmallestCounty = 2.0e6f;

        // The map as a grid, to measure how far every place is from the border of its district.
        constexpr int kSide = 300;
        constexpr float kCell = 20.0f;
        constexpr float kHalf = kSide * kCell * 0.5f;

        // The cells whose middle is between two coordinates.
        int FirstCell(float from)
        {
            return std::clamp(static_cast<int>(std::ceil((from + kHalf) / kCell - 0.5f)), 0, kSide);
        }
        int EndCell(float to)
        {
            return std::clamp(static_cast<int>(std::floor((to + kHalf) / kCell - 0.5f)) + 1, 0, kSide);
        }
        float CellMiddle(int cell)
        {
            return (static_cast<float>(cell) + 0.5f) * kCell - kHalf;
        }
    }

    void Districts::Read(const map::HeightGrid& ground)
    {
        districts_.clear();
        pieces_.clear();
        std::vector<std::string_view> keys; // of the districts
        for (const GameZone& zone : GameZones())
        {
            const std::string_view key(zone.textKey, strnlen(zone.textKey, sizeof(zone.textKey)));
            auto known = std::ranges::find(keys, key);
            if (known == keys.end())
            {
                District& district = districts_.emplace_back();
                district.name = localization::FromGame(TheText.Get(std::string(key).c_str()));
                known = keys.insert(keys.end(), key);
            }
            const auto index = static_cast<std::size_t>(known - keys.begin());
            const Area area{static_cast<float>(zone.x1), static_cast<float>(zone.y1), static_cast<float>(zone.x2),
                            static_cast<float>(zone.y2)};
            districts_[index].areas.push_back(area);
            districts_[index].size += area.Size();
            pieces_.push_back({area, index});
        }
        // The game compares them the same way: by the length of two sides.
        std::ranges::stable_sort(pieces_, {}, [](const Piece& piece)
                                 { return piece.area.right - piece.area.left + piece.area.top - piece.area.bottom; });
        FindMiddles(ground);
    }

    void Districts::FindMiddles(const map::HeightGrid& ground)
    {
        // Which district every cell belongs to: the smaller ones are painted over the larger ones.
        constexpr std::uint16_t kNone = 0xFFFF;
        std::vector<std::uint16_t> owner(static_cast<std::size_t>(kSide) * kSide, kNone);
        for (auto piece = pieces_.rbegin(); piece != pieces_.rend(); ++piece)
        {
            const int left = FirstCell(piece->area.left);
            const int right = EndCell(piece->area.right);
            for (int y = FirstCell(piece->area.bottom); y < EndCell(piece->area.top); ++y)
            {
                std::fill(owner.begin() + y * kSide + left, owner.begin() + y * kSide + std::max(left, right),
                          static_cast<std::uint16_t>(piece->district));
            }
        }

        // How many cells it is to the nearest border: once from the bottom left, once from the top right.
        std::vector<std::uint16_t> depth(owner.size(), 0);
        const auto deepen = [&](int x, int y, int step)
        {
            const std::size_t cell = static_cast<std::size_t>(y) * kSide + x;
            const auto from = [&](int nx, int ny) -> int
            {
                if (nx < 0 || ny < 0 || nx >= kSide || ny >= kSide)
                {
                    return 0;
                }
                const std::size_t next = static_cast<std::size_t>(ny) * kSide + nx;
                return owner[next] == owner[cell] ? depth[next] : 0;
            };
            return 1 + std::min({from(x + step, y), from(x, y + step), from(x + step, y + step), from(x - step, y + step)});
        };
        for (int y = 0; y < kSide; ++y)
        {
            for (int x = 0; x < kSide; ++x)
            {
                depth[static_cast<std::size_t>(y) * kSide + x] = static_cast<std::uint16_t>(deepen(x, y, -1));
            }
        }
        std::vector<int> deepest(districts_.size(), 0);
        std::vector<int> cells(districts_.size(), 0);
        std::vector<int> wet(districts_.size(), 0);
        for (int y = kSide - 1; y >= 0; --y)
        {
            for (int x = kSide - 1; x >= 0; --x)
            {
                const std::size_t cell = static_cast<std::size_t>(y) * kSide + x;
                depth[cell] = static_cast<std::uint16_t>(std::min<int>(depth[cell], deepen(x, y, 1)));
                const std::uint16_t index = owner[cell];
                if (index == kNone)
                {
                    continue;
                }
                ++cells[index];
                wet[index] += ground.At(CellMiddle(x), CellMiddle(y)) < 0.5f ? 1 : 0;
                if (depth[cell] > deepest[index])
                {
                    deepest[index] = depth[cell];
                    districts_[index].middleX = CellMiddle(x);
                    districts_[index].middleY = CellMiddle(y);
                }
            }
        }

        for (std::size_t i = 0; i < districts_.size(); ++i)
        {
            District& district = districts_[i];
            const Area& largest = *std::ranges::max_element(district.areas, {}, &Area::Size);
            if (i == 0) // the game has the whole map first
            {
                district.kind = District::Kind::State;
            }
            else if (district.size >= kSmallestCounty)
            {
                district.kind = District::Kind::County;
            }
            else if (wet[i] * 10 > cells[i] * 7)
            {
                district.kind = District::Kind::Water;
            }
            // Districts cover most of a city, so what is left of it has no middle.
            if (district.kind == District::Kind::County || deepest[i] == 0)
            {
                district.middleX = (largest.left + largest.right) * 0.5f;
                district.middleY = (largest.bottom + largest.top) * 0.5f;
            }
        }
    }

    const District* Districts::At(float x, float y) const
    {
        const auto piece = std::ranges::find_if(pieces_, [&](const Piece& known) { return known.area.Contains(x, y); });
        if (piece != pieces_.end())
        {
            return &districts_[piece->district];
        }
        return districts_.empty() ? nullptr : &districts_.front();
    }

    const District* Districts::CountyAt(float x, float y) const
    {
        const auto piece = std::ranges::find_if(pieces_, [&](const Piece& known)
                                                { return districts_[known.district].kind == District::Kind::County &&
                                                         known.area.Contains(x, y); });
        return piece != pieces_.end() ? &districts_[piece->district] : At(x, y);
    }

    std::vector<std::vector<map::GroundPoint>> Districts::BordersOf(const District& district) const
    {
        const auto within = [&](float x, float y)
        { return std::ranges::any_of(district.areas, [&](const Area& area) { return area.Contains(x, y); }); };

        // The answer changes only at the sides of areas that touch the district.
        const bool county = district.kind == District::Kind::County;
        std::vector<float> xs;
        std::vector<float> ys;
        for (const Piece& piece : pieces_)
        {
            const bool own = &districts_[piece.district] == &district;
            const bool touches = std::ranges::any_of(district.areas, [&](const Area& area)
                                                     { return piece.area.left <= area.right && area.left <= piece.area.right &&
                                                              piece.area.bottom <= area.top && area.bottom <= piece.area.top; });
            if (own || (touches && !county))
            {
                xs.insert(xs.end(), {piece.area.left, piece.area.right});
                ys.insert(ys.end(), {piece.area.bottom, piece.area.top});
            }
        }
        const float cut = county ? 120.0f : 36.0f;
        return map::TraceBorders(std::move(xs), std::move(ys), [&](float x, float y)
                                 { return within(x, y) && (county || At(x, y) == &district); }, cut);
    }

    std::string Districts::NameAt(float x, float y) const
    {
        const District* district = At(x, y);
        return district ? district->name : std::string();
    }
}
