#include "core/Memory.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>

#include <cstdint>

namespace parallax::memory
{
    bool CanRead(const void* address, std::size_t size)
    {
        const auto begin = reinterpret_cast<std::uintptr_t>(address);
        if (begin == 0 || size == 0 || begin + size < begin)
        {
            return false;
        }
        for (std::uintptr_t at = begin; at < begin + size;)
        {
            MEMORY_BASIC_INFORMATION region{};
            if (VirtualQuery(reinterpret_cast<const void*>(at), &region, sizeof(region)) == 0 ||
                region.State != MEM_COMMIT || (region.Protect & (PAGE_NOACCESS | PAGE_GUARD)) != 0)
            {
                return false;
            }
            at = reinterpret_cast<std::uintptr_t>(region.BaseAddress) + region.RegionSize;
        }
        return true;
    }
}
