// The text files that describe the world of the game (.ide, .ipl): sections with a name, and rows of fields in them.
//
//     objs
//     3167, trailer_large1_01, vgsn_trailer, 299, 0
//     end

#pragma once

#include <cstddef>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "core/files/Bytes.h"

namespace parallax::files
{
    // The fields of one row.
    class Row
    {
    public:
        explicit Row(std::span<const std::string_view> fields) : fields_(fields)
        {
        }

        std::size_t Size() const
        {
            return fields_.size();
        }

        // They throw FileError if there is no such field, or if it is no number.
        std::string Name(std::size_t index) const;
        int Integer(std::size_t index) const;
        float Number(std::size_t index) const;

    private:
        std::string_view Field(std::size_t index) const;

        std::span<const std::string_view> fields_;
    };

    // Splits a line at commas and spaces, without the comment after a '#'.
    void SplitFields(std::string_view line, std::vector<std::string_view>& fields);

    // Calls use(line) for every line of a text.
    template <typename Use>
    void ForEachLine(std::string_view text, Use&& use)
    {
        while (!text.empty())
        {
            const std::size_t end = text.find_first_of("\r\n");
            use(text.substr(0, end));
            text.remove_prefix(end == std::string_view::npos ? text.size() : end + 1);
        }
    }

    // Calls use(section, row) for every row of a text. A row that can't be understood is left out: the game skips such
    // rows too, and mods do have them. Returns how many there were.
    template <typename Use>
    int ForEachRow(std::string_view text, Use&& use)
    {
        std::string section;
        std::vector<std::string_view> fields;
        int damaged = 0;
        ForEachLine(text, [&](std::string_view line)
        {
            SplitFields(line, fields);
            if (fields.empty())
            {
                return;
            }
            if (section.empty())
            {
                section = Lower(fields[0]);
            }
            else if (fields.size() == 1 && Lower(fields[0]) == "end")
            {
                section.clear();
            }
            else
            {
                try
                {
                    use(std::string_view(section), Row(fields));
                }
                catch (const FileError&)
                {
                    ++damaged;
                }
            }
        });
        return damaged;
    }
}
