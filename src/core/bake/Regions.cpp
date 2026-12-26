#include "core/bake/Regions.h"

#include <cstddef>

#include "core/bake/Sets.h"

namespace parallax::bake
{
    Regions::Regions(const Grid<std::uint8_t>& picture, bool diagonal)
    {
        std::vector<std::uint8_t> values;
        std::vector<std::size_t> firstOfRow(static_cast<std::size_t>(picture.Height()) + 1);
        for (int y = 0; y < picture.Height(); ++y)
        {
            firstOfRow[y] = runs_.size();
            const std::uint8_t* row = picture.Row(y);
            for (int x = 0; x < picture.Width();)
            {
                const int first = x;
                const std::uint8_t value = row[x];
                while (++x < picture.Width() && row[x] == value)
                {
                }
                runs_.push_back({static_cast<std::uint16_t>(y), static_cast<std::uint16_t>(first),
                                 static_cast<std::uint16_t>(x - 1), 0});
                values.push_back(value);
            }
        }
        firstOfRow[picture.Height()] = runs_.size();

        Sets sets(runs_.size());
        const int reach = diagonal ? 1 : 0;
        for (int y = 1; y < picture.Height(); ++y)
        {
            std::size_t below = firstOfRow[y - 1];
            for (std::size_t i = firstOfRow[y]; i < firstOfRow[y + 1]; ++i)
            {
                while (runs_[below].last + reach < runs_[i].first)
                {
                    ++below;
                }
                for (std::size_t j = below; j < firstOfRow[y] && runs_[j].first <= runs_[i].last + reach; ++j)
                {
                    if (values[i] == values[j])
                    {
                        sets.Join(static_cast<std::uint32_t>(i), static_cast<std::uint32_t>(j));
                    }
                }
            }
        }

        regions_.resize(sets.Number());
        for (std::size_t i = 0; i < runs_.size(); ++i)
        {
            runs_[i].region = sets.Group(static_cast<std::uint32_t>(i));
            Region& region = regions_[runs_[i].region];
            region.value = values[i];
            region.area += static_cast<std::uint32_t>(runs_[i].last - runs_[i].first + 1);
        }
    }
}
