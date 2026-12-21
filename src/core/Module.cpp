#include "core/Module.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <string>

// Provided by the MSVC linker: the start of the module this code is linked into,
// which is the mod's ASI rather than the game executable.
extern "C" IMAGE_DOS_HEADER __ImageBase;

namespace parallax
{
    std::filesystem::path ModuleDirectory()
    {
        std::wstring path(MAX_PATH, L'\0');
        for (;;)
        {
            const DWORD length = GetModuleFileNameW(reinterpret_cast<HMODULE>(&__ImageBase), path.data(),
                                                    static_cast<DWORD>(path.size()));
            if (length == 0)
            {
                return {};
            }
            if (length < path.size())
            {
                path.resize(length);
                return std::filesystem::path(path).parent_path();
            }
            // The path didn't fit: grow the buffer and try again.
            path.resize(path.size() * 2);
        }
    }

    std::filesystem::path AssetDirectory()
    {
        return ModuleDirectory() / "ParallaxHUD";
    }
}
