// Plays the radio on the settings screen's Audio tab, as the stock Audio page does, so the player can
// hear the station, the radio volume and the equalizer while changing them.

#pragma once

namespace parallax::sa::radio_preview
{
    // Installs the hook that lets the radio play outside a vehicle. Call once, after the game version check.
    void Install();

    // Keeps the station chosen in the settings playing, and tunes to another one when the choice changes.
    // Call every frame while the radio should be heard.
    void Play();

    // Turns the radio off. Does nothing if it isn't playing.
    void Stop();
}
