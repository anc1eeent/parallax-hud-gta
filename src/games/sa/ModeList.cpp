#include "games/sa/ModeList.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>

#include "core/Memory.h"

namespace parallax::sa::mode_list
{
    bool IsSound(const char* const* list, int count)
    {
        if (!list || count <= 0)
        {
            return true; // nothing to follow
        }
        const auto size = static_cast<std::size_t>(count);
        if (reinterpret_cast<std::uintptr_t>(list) % alignof(const char*) != 0 ||
            !memory::CanRead(list, size * sizeof(*list)))
        {
            return false;
        }
        return std::ranges::all_of(std::span(list, size), [](const char* text)
        {
            constexpr std::size_t kShortest = sizeof("640 X 480 X 16");
            return !text || (memory::CanRead(text, kShortest) && *text >= '1' && *text <= '9');
        });
    }
}
