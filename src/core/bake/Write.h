// Writes numbers and structures to a file as they are in memory.

#pragma once

#include <cstddef>
#include <ostream>
#include <type_traits>
#include <vector>

namespace parallax::bake
{
    template <typename T>
        requires std::is_trivially_copyable_v<T>
    void WriteMany(std::ostream& file, const T* values, std::size_t count)
    {
        file.write(reinterpret_cast<const char*>(values), static_cast<std::streamsize>(count * sizeof(T)));
    }

    template <typename T>
    void WriteMany(std::ostream& file, const std::vector<T>& values)
    {
        WriteMany(file, values.data(), values.size());
    }

    template <typename T>
    void WriteOne(std::ostream& file, const T& value)
    {
        WriteMany(file, &value, 1);
    }
}
