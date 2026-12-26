// Numbers that are joined into groups: which pixels belong to one lake, which corners to one house.

#pragma once

#include <cstddef>
#include <cstdint>
#include <numeric>
#include <vector>

namespace parallax::bake
{
    class Sets
    {
    public:
        explicit Sets(std::size_t count) : parents_(count)
        {
            std::iota(parents_.begin(), parents_.end(), 0u);
        }

        // The lowest number of the group.
        std::uint32_t Find(std::uint32_t i)
        {
            while (parents_[i] != i)
            {
                parents_[i] = parents_[parents_[i]];
                i = parents_[i];
            }
            return i;
        }

        void Join(std::uint32_t a, std::uint32_t b)
        {
            a = Find(a);
            b = Find(b);
            if (a < b)
            {
                parents_[b] = a;
            }
            else
            {
                parents_[a] = b;
            }
        }

        // Numbers the groups from 0 in the order of their first members. Returns how many there are; after that
        // Group(i) is the number of the group of i.
        std::uint32_t Number()
        {
            std::uint32_t count = 0;
            for (std::uint32_t i = 0; i < parents_.size(); ++i)
            {
                // The lowest member comes first and already has its number when the others look at it.
                parents_[i] = parents_[i] == i ? count++ : parents_[parents_[i]];
            }
            return count;
        }

        std::uint32_t Group(std::uint32_t i) const
        {
            return parents_[i];
        }

    private:
        std::vector<std::uint32_t> parents_;
    };
}
