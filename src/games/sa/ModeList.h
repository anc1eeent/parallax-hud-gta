// The game's list of video modes: for each mode a text such as "1920 X 1080 X 32", or null if the game doesn't offer it.
//
// In some games with many mods the pointer to the list is overwritten. The game then crashes when it frees the list on its
// way out, so the mod looks at the list first.

#pragma once

namespace parallax::sa::mode_list
{
    // True if the list can be read and every text in it looks like a mode. An absent list is fine too.
    bool IsSound(const char* const* list, int count);
}
