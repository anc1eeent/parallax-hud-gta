// Debug keys for making panorama scenes. Debug builds only.
//
//   F6  Read scenes.json again and show the current scene with the changes.
//   F7  Show the next scene in the file.
//   F8  Capture the current camera shot: it goes to the clipboard and the log, ready to paste into
//       scenes.json. Works in normal play too: find a view (a helicopter or a jetpack helps), press F8.

#pragma once

namespace parallax::sa::scene_tools
{
    // Registers the keys and the on-screen notes. Call once, after the game version check.
    void Install();
}
