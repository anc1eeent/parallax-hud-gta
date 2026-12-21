// Where the mod itself lives on disk.

#pragma once

#include <filesystem>

namespace parallax
{
    // The folder the mod's ASI was loaded from. The log file and the mod's own files (fonts and so
    // on, in the ParallaxHUD subfolder) live there. Empty if Windows can't tell.
    std::filesystem::path ModuleDirectory();

    // The folder with the files the mod ships next to its ASI: <ASI folder>/ParallaxHUD.
    std::filesystem::path AssetDirectory();
}
