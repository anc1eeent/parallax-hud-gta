// The fonts the UI uses, loaded from the mod's folder: <ASI folder>/ParallaxHUD/fonts.
//
// Rethink Sans for text and Saira ExtraCondensed for headings, tabs and key prompts: the closest
// open-licensed (OFL) match to the GTA 6 interface fonts.

#pragma once

#include "core/render/Font.h"

namespace parallax::sa::fonts
{
    // Loads the font files and frees their textures when the game shuts down its renderer.
    // Call once, after the game version check.
    void Install();

    // Frees the glyph textures of every font; they are rebuilt on next use. For when the screen size
    // changes: the old size's textures would only take up memory.
    void ReleaseAtlases();

    // Each returns nullptr if its file failed to load; text drawn with it is then skipped.
    const render::Font* Text();        // Rethink Sans Regular: body text, descriptions
    const render::Font* TextMedium();  // Rethink Sans Medium: menu items
    const render::Font* TextBold();    // Rethink Sans Bold: emphasis
    const render::Font* Heading();     // Saira ExtraCondensed SemiBold: headings, tabs, prompt labels
    const render::Font* HeadingBold(); // Saira ExtraCondensed Bold: key caps
}
