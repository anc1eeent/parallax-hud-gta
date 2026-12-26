#include "core/files/TextTable.h"

#include <charconv>
#include <cstddef>
#include <format>

namespace parallax::files
{
    namespace
    {
        template <typename T>
        T Parse(std::string_view field)
        {
            if (field.starts_with('+'))
            {
                field.remove_prefix(1);
            }
            T value{};
            const auto [end, error] = std::from_chars(field.data(), field.data() + field.size(), value);
            if (error != std::errc())
            {
                throw FileError(std::format("'{}' is no number", field));
            }
            return value;
        }
    }

    std::string_view Row::Field(std::size_t index) const
    {
        if (index >= fields_.size())
        {
            throw FileError("the row is too short");
        }
        return fields_[index];
    }

    std::string Row::Name(std::size_t index) const
    {
        std::string_view field = Field(index);
        if (field.starts_with('"'))
        {
            field.remove_prefix(1);
        }
        if (field.ends_with('"'))
        {
            field.remove_suffix(1);
        }
        return Lower(field);
    }

    int Row::Integer(std::size_t index) const
    {
        return Parse<int>(Field(index));
    }

    float Row::Number(std::size_t index) const
    {
        return Parse<float>(Field(index));
    }

    void SplitFields(std::string_view line, std::vector<std::string_view>& fields)
    {
        constexpr std::string_view kSeparators = " \t,";
        fields.clear();
        line = line.substr(0, line.find('#'));
        while (true)
        {
            const std::size_t start = line.find_first_not_of(kSeparators);
            if (start == std::string_view::npos)
            {
                return;
            }
            line.remove_prefix(start);
            const std::size_t end = line.find_first_of(kSeparators);
            fields.push_back(line.substr(0, end));
            if (end == std::string_view::npos)
            {
                return;
            }
            line.remove_prefix(end);
        }
    }
}
