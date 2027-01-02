// Looking into memory that belongs to another mod, where a pointer may lead nowhere.

#pragma once

#include <cstddef>

namespace parallax::memory
{
    // True if all of it can be read now. It asks Windows, so it is not for thousands of places in a frame.
    bool CanRead(const void* address, std::size_t size);
}
