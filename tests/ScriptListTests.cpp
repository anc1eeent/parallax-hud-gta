#include "doctest/doctest.h"

#include <array>
#include <string>
#include <vector>

#include "games/sa/ScriptList.h"

using namespace parallax::sa;

namespace
{
    struct Script
    {
        Script* m_pNext = nullptr;
        Script* m_pPrev = nullptr;
        char name = ' ';
        bool isOfCleo = false;
    };

    // Small letters are scripts of CLEO.
    struct Game
    {
        std::array<Script, 8> scripts{};
        Script* first = nullptr;

        explicit Game(const std::string& names)
        {
            for (std::size_t i = names.size(); i-- > 0;)
            {
                scripts[i].name = names[i];
                scripts[i].isOfCleo = names[i] >= 'a';
                script_list::PutBack(first, std::vector{&scripts[i]});
            }
        }

        // Forwards, and the same read backwards, so that both kinds of links are checked.
        std::string Names() const
        {
            std::string forwards;
            std::string backwards;
            const Script* last = nullptr;
            for (const Script* script = first; script; script = script->m_pNext)
            {
                forwards += script->name;
                last = script;
            }
            for (const Script* script = last; script; script = script->m_pPrev)
            {
                backwards.insert(backwards.begin(), script->name);
            }
            return forwards == backwards ? forwards : forwards + " / " + backwards;
        }

        std::vector<Script*> TakeCleo()
        {
            return script_list::TakeOut(first, [](const Script& script) { return script.isOfCleo; });
        }
    };
}

TEST_CASE("scripts of CLEO leave the list for a moment and come back in their order")
{
    for (const auto& [all, own, after] : {std::array<std::string, 3>{"abM", "M", "abM"},
                                         {"aMbNc", "MN", "abcMN"},
                                         {"MN", "MN", "MN"},
                                         {"abc", "", "abc"},
                                         {"", "", ""}})
    {
        Game game(all);
        REQUIRE(game.Names() == all);
        const std::vector<Script*> taken = game.TakeCleo();
        CHECK(game.Names() == own);
        script_list::PutBack(game.first, taken);
        CHECK(game.Names() == after);
    }
}

TEST_CASE("a script that the game starts meanwhile stays in the list")
{
    Game game("aM");
    const std::vector<Script*> taken = game.TakeCleo();
    Script started{.name = 'S'};
    script_list::PutBack(game.first, std::vector{&started});
    script_list::PutBack(game.first, taken);
    CHECK(game.Names() == "aSM");
}

TEST_CASE("a list that goes round in circles is left alone")
{
    Game game("aM");
    game.scripts[1].m_pNext = &game.scripts[0];
    CHECK(game.TakeCleo().empty());
    CHECK(game.first == &game.scripts[0]);
    CHECK(game.first->m_pNext == &game.scripts[1]);
}

TEST_CASE("a script of CLEO is known by the place of its code")
{
    static const std::array<unsigned char, script_list::kGameScripts + 2> memory{};
    const unsigned char* own = memory.data() + 1;
    CHECK_FALSE(script_list::IsFromOutside(nullptr, own)); // the main script
    CHECK_FALSE(script_list::IsFromOutside(own, own));
    CHECK_FALSE(script_list::IsFromOutside(own + script_list::kGameScripts - 1, own));
    CHECK(script_list::IsFromOutside(own - 1, own));
    CHECK(script_list::IsFromOutside(own + script_list::kGameScripts, own));
}
