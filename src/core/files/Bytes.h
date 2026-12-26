// Reads values one after another from a block of memory, and never past its end.
//
// The files of the game may be damaged or changed by other mods, so no length in them is trusted.

#pragma once

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

namespace parallax::files
{
    // A file of the game is missing or damaged. The message says which one and what is wrong with it.
    class FileError : public std::runtime_error
    {
    public:
        using std::runtime_error::runtime_error;
    };

    using Bytes = std::span<const std::byte>;

    // The names in the files are not case-sensitive, so all of them are kept in lower case.
    inline std::string Lower(std::string_view text)
    {
        std::string result(text);
        std::ranges::transform(result, result.begin(),
                               [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; });
        return result;
    }

    // A name in a field of fixed length ends at the first zero.
    inline std::string FixedName(Bytes field)
    {
        const char* text = reinterpret_cast<const char*>(field.data());
        return Lower(std::string_view(text, std::find(text, text + field.size(), '\0')));
    }

    class ByteReader
    {
    public:
        explicit ByteReader(Bytes data) : data_(data)
        {
        }

        std::size_t Left() const
        {
            return data_.size() - at_;
        }

        Bytes Take(std::size_t length)
        {
            if (length > Left())
            {
                throw FileError("the data ends early");
            }
            const Bytes taken = data_.subspan(at_, length);
            at_ += length;
            return taken;
        }

        void Skip(std::size_t length)
        {
            Take(length);
        }

        template <typename T>
        T Read()
        {
            static_assert(std::is_trivially_copyable_v<T>);
            T value;
            std::memcpy(&value, Take(sizeof(T)).data(), sizeof(T));
            return value;
        }

        template <typename T>
        std::vector<T> ReadMany(std::size_t count)
        {
            static_assert(std::is_trivially_copyable_v<T>);
            if (count > Left() / sizeof(T))
            {
                throw FileError("the data ends early");
            }
            std::vector<T> values(count);
            if (count > 0)
            {
                std::memcpy(values.data(), Take(count * sizeof(T)).data(), count * sizeof(T));
            }
            return values;
        }

        std::string ReadName(std::size_t length)
        {
            return FixedName(Take(length));
        }

    private:
        Bytes data_;
        std::size_t at_ = 0;
    };
}
