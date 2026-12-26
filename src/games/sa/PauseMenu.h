// The pause menu, in the style of GTA 6's: a panel on the left over the blurred game.
//
// The game keeps running its own menu: opening and closing it, pausing the world and sound, and the pages
// the mod hasn't replaced: Brief, Stats, and the map when there is no scene for the mod's own. The mod draws
// the main page and the Game page and handles the input there. Which page is open is always the game's own
// state, so leaving a stock page leads back here by itself. See docs/research/menu-manager.md.
//
// Keyboard: Up / Down pick an item, Enter opens it, Esc or Backspace goes back. The mouse and a gamepad's
// D-pad, Cross and Triangle work too.

#pragma once

namespace parallax::sa::pause_menu
{
    // Installs the hooks. Call once, after fonts::Install().
    void Install();
}
