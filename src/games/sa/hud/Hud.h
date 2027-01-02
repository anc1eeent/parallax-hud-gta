// The mod's own HUD in the place of the stock one: thin bars, stars, the weapon, money and the live 3D map in the corner.
//
// PROTOTYPE for version 0.3. By default a part is on the screen only while there is a reason for it. Two keys are for
// trying it out:
//
//     F5           dynamic HUD, everything all the time, the stock HUD
//     Shift + F5   what it costs, in numbers

#pragma once

namespace parallax::sa::hud
{
    // Takes over the stock HUD. Call once, after the game version check.
    void Install();
}
