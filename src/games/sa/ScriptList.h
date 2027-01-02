// The list of the scripts that the game runs: telling its own from those of CLEO, and taking some out for a moment.
//
// The functions work with everything that has m_pNext and m_pPrev, so that they can be tested without the game.

#pragma once

#include <cstddef>
#include <vector>

namespace parallax::sa::script_list
{
    // A damaged list could go round in circles.
    inline constexpr std::size_t kMostScripts = 1000;

    // The main script, and the mission after it.
    inline constexpr std::size_t kGameScripts = 200'000 + 69'000;

    // Scripts of CLEO have their code in memory of their own. `code` is null for the main script.
    inline bool IsFromOutside(const unsigned char* code, const unsigned char* gameScripts)
    {
        return code && (code < gameScripts || code >= gameScripts + kGameScripts);
    }

    // Takes the wanted scripts out of the list, and returns them in their order. Takes none if the list looks damaged.
    template <class Script, class Wanted>
    std::vector<Script*> TakeOut(Script*& first, Wanted isWanted)
    {
        std::vector<Script*> taken;
        std::size_t count = 0;
        for (Script* script = first; script; script = script->m_pNext)
        {
            if (++count > kMostScripts)
            {
                return {};
            }
            if (isWanted(*script))
            {
                taken.push_back(script);
            }
        }
        for (Script* script : taken)
        {
            (script->m_pPrev ? script->m_pPrev->m_pNext : first) = script->m_pNext;
            if (script->m_pNext)
            {
                script->m_pNext->m_pPrev = script->m_pPrev;
            }
            script->m_pNext = nullptr;
            script->m_pPrev = nullptr;
        }
        return taken;
    }

    // Puts scripts to the front of the list, where the game puts new ones too, and keeps their order.
    template <class Script>
    void PutBack(Script*& first, const std::vector<Script*>& scripts)
    {
        for (auto script = scripts.rbegin(); script != scripts.rend(); ++script)
        {
            (*script)->m_pPrev = nullptr;
            (*script)->m_pNext = first;
            if (first)
            {
                first->m_pPrev = *script;
            }
            first = *script;
        }
    }
}
