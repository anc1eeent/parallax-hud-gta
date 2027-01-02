#include "doctest/doctest.h"

#include <array>
#include <cstdint>

#include "games/sa/ModeList.h"

using parallax::sa::mode_list::IsSound;

TEST_CASE("the game's own list of video modes is sound")
{
    const std::array<const char*, 4> modes{nullptr, "640 X 480 X 32", nullptr, "1920 X 1080 X 32"};
    CHECK(IsSound(modes.data(), static_cast<int>(modes.size())));
    CHECK(IsSound(nullptr, 43)); // not made yet
    CHECK(IsSound(modes.data(), 0));
}

TEST_CASE("a damaged list of video modes is noticed")
{
    // The pointer from the crashes in #140.
    CHECK_FALSE(IsSound(reinterpret_cast<const char* const*>(std::uintptr_t{0x02150206}), 43));
    // Memory that nobody has.
    CHECK_FALSE(IsSound(reinterpret_cast<const char* const*>(std::uintptr_t{0x1000}), 43));

    const std::array<const char*, 2> leadsNowhere{"640 X 480 X 32", reinterpret_cast<const char*>(std::uintptr_t{0x8})};
    CHECK_FALSE(IsSound(leadsNowhere.data(), static_cast<int>(leadsNowhere.size())));
    const std::array<const char*, 2> somethingElse{"640 X 480 X 32", "a text of another mod"};
    CHECK_FALSE(IsSound(somethingElse.data(), static_cast<int>(somethingElse.size())));
}
