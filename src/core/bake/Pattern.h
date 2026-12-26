// Finds words in the names of textures and models, with a small part of the usual regular expressions:
//
//     abc   a|b   (a|b)   .   \d   [ab]   ^   $   ?   *   (?!a)   (?=a)   (?<!a)   (?<=a)
//
// std::regex has no look behind, and with patterns as long as the ones of the map it takes seconds instead of
// milliseconds.

#pragma once

#include <bitset>
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

namespace parallax::bake
{
    class Pattern
    {
    public:
        // Throws std::invalid_argument if the pattern has a mistake.
        explicit Pattern(std::string_view source);

        // Whether the pattern is somewhere in the text.
        bool IsIn(std::string_view text) const;

    private:
        enum class Kind : std::uint8_t
        {
            Character, // one of a set
            Choice,    // go on here, or at `target` if that fails
            Jump,
            Start,
            End,
            Look,      // the pattern that follows, up to a Done, must match or not; then go on at `target`
            Done,
        };

        struct Step
        {
            Kind kind = Kind::Done;
            bool behind = false;
            bool negative = false;
            std::uint32_t target = 0;
            std::bitset<256> set{};
        };

        class Parser;

        static constexpr std::size_t kNoMatch = static_cast<std::size_t>(-1);

        // Where the match ends that starts at `at`.
        std::size_t Match(std::size_t step, std::string_view text, std::size_t at) const;
        bool Holds(const Step& look, std::size_t step, std::string_view text, std::size_t at) const;

        std::vector<Step> steps_;
        std::bitset<256> first_; // a match can only start with one of these characters
        bool anyStart_ = false;
    };
}
