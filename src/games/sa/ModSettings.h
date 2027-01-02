// What the player can choose about the mod itself. The game's settings file has no room for it, so it has a file of
// its own: ParallaxHUD/settings.json.

#pragma once

#include <array>
#include <string>

namespace parallax::sa::mod_settings
{
    // All of them in one line, for the log.
    std::string Describe();

    // The language of the mod's own texts. The game's own setting doesn't know the last four.
    enum class Menus
    {
        LikeGame,
        English,
        Ukrainian,
        Russian,
        Portuguese,
        Turkish,
    };
    Menus MenuLanguage();
    void SetMenuLanguage(Menus language);

    // Which gamepad the prompts show. Automatic goes by what is known about the connected one.
    enum class Buttons
    {
        Automatic,
        Xbox,
        PlayStation,
    };
    Buttons ButtonIcons();
    void SetButtonIcons(Buttons buttons);

    // When the game is saved by itself.
    enum class Autosaves
    {
        Off,
        AfterMissions,
        // After missions, and when so much time has passed since the last one.
        Every5Minutes,
        Every10Minutes,
        Every30Minutes,
    };
    Autosaves Autosave();
    void SetAutosave(Autosaves when);
    int AutosaveMinutes(); // 0 without a time

    // Behind the start menu is a living town. Otherwise it has a plain background, and the game doesn't load a town for it.
    bool Panorama();
    void SetPanorama(bool on);

    // The map hides the places where the player has never been.
    bool MapFog();
    void SetMapFog(bool on);

    // The map shows the territories of the gangs.
    bool MapTerritories();
    void SetMapTerritories(bool on);

    // What the small map in the corner of the screen shows.
    enum class Minimaps
    {
        Simple, // land, water and roads in plain colors
        City,   // the same 3D map as in the pause menu
    };
    Minimaps Minimap();
    void SetMinimap(Minimaps look);

    // The colors of the simple one. Automatic goes by the clock of the game.
    enum class MinimapShades
    {
        Automatic,
        Light,
        Dark,
    };
    MinimapShades MinimapShade();
    void SetMinimapShade(MinimapShades shade);

    // How many rows of pixels the 3D map is drawn with, from few to many. Zero is as many as the screen has.
    inline constexpr std::array kMapHeights{540, 720, 900, 0};
    int MapHeight();
    void SetMapHeight(int pixels); // one of these
}
