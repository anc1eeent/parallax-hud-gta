// Writes into the log what happened when the game crashes or ends by itself: the error, the file and the place in it, and
// the calls that led there. That tells which of the many mods in a game it was.
//
// Places look like "CLEO+.cleo+0x13d3e": the file and the distance from its beginning. In the game's own program they are
// addresses, "gta_sa.exe 0x0053BEE0", because everybody who works on mods knows them that way. The .pdb file of a release
// turns a place in the mod into a line of its code (see CONTRIBUTING.md).
//
// Three ways lead here:
//
//   - Windows asks every program what to do with an error that nobody has handled. Other mods want to answer too, and only
//     the last one gets the question, so Renew() takes the place again and again. The others are still asked afterwards.
//   - Windows also tells about every error at once, before anybody handles it. Some mods cause errors on purpose and handle
//     them, so these only get one line each, and not many.
//   - The mod itself notices when Windows takes it away although the game hasn't closed: somebody has ended the program.
//
// Nothing here takes memory or waits for a lock, because the crash may have left both in any state.

#pragma once

#include "core/Log.h"

namespace parallax::crash
{
    // Call once, as early as possible, in the thread of the game.
    void Install();

    // Call now and then, for example with every new world.
    void Renew();

    // Adds lines of its own to a report, with log::WriteSafely(). It must not take memory either.
    using Describe = void (*)();
    void AddDescription(Describe describe);

    // The file that an address belongs to, and the place in it.
    struct Place
    {
        char text[96];
    };
    Place PlaceOf(const void* address);

    // True if the address is in the program itself, and not in a library or a mod.
    bool IsInProgram(const void* address);

    // Writes where a thread is now and how it got there. The thread stands still for a moment.
    void WriteThread(log::Level level, void* thread);

    // How much memory the program can still get, in megabytes: all of it, and the largest piece.
    struct Room
    {
        unsigned int free = 0;
        unsigned int largest = 0;
    };
    Room FindRoom();

    // Windows takes the mod away. `closed` is false if the game hasn't closed in the usual way.
    void OnProgramEnds(bool closed);

    // Call last, when the mod is taken away: Windows must not call it any more.
    void StopListening();
}
