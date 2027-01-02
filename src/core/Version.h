// ParallaxHUD version and build information.

#pragma once

#include <string_view>

namespace parallax
{
    // The single place where the mod version is defined. Follows Semantic Versioning;
    // "-dev" marks builds made between releases.
    inline constexpr std::string_view kVersion = "0.3.0-dev";

    // What exactly was built, for the log: "v0.2.4-rc.3 1a2b3c4". GitHub Actions knows it; a build from Visual Studio has none.
#ifdef PARALLAX_BUILD
    inline constexpr std::string_view kBuild = PARALLAX_BUILD;
#else
    inline constexpr std::string_view kBuild = "own build";
#endif

#ifdef _DEBUG
    inline constexpr std::string_view kBuildConfiguration = "Debug";
#else
    inline constexpr std::string_view kBuildConfiguration = "Release";
#endif
}
