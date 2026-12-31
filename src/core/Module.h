// Where the mod itself, the game and other mods live on disk.

#pragma once

#include <filesystem>

namespace parallax
{
    // The folder the mod's ASI was loaded from. The log file and the mod's own files (fonts and so
    // on, in the ParallaxHUD subfolder) live there. Empty if Windows can't tell.
    std::filesystem::path ModuleDirectory();

    // The folder with the files the mod ships next to its ASI: <ASI folder>/ParallaxHUD.
    std::filesystem::path AssetDirectory();

    // The folder of the game's program, wherever it was started from. Empty if Windows can't tell.
    std::filesystem::path ProgramDirectory();

    // The folder of another mod that is loaded, by the name of its file, such as L"modloader.asi". Empty if it isn't loaded.
    std::filesystem::path DirectoryOf(const wchar_t* file);

    // Windows is ending the program and lets every library destroy what it still has. Other mods may be gone already, and
    // what belongs to the video card must not be freed any more: that would go through them.
    bool ProgramEnds();
}
