// What the player can choose about the mod itself. The game's settings file has no room for it, so it has a file of
// its own: ParallaxHUD/settings.json.

#pragma once

namespace parallax::sa::mod_settings
{
    // The map hides the places where the player has never been.
    bool MapFog();
    void SetMapFog(bool on);
}
