// ParallaxHUD version and build information.

#pragma once

#include <string_view>

namespace parallax
{
    // The single place where the mod version is defined. Follows Semantic Versioning;
    // "-dev" marks builds made between releases.
    inline constexpr std::string_view kVersion = "0.1.0-dev";

#ifdef _DEBUG
    inline constexpr std::string_view kBuildConfiguration = "Debug";
#else
    inline constexpr std::string_view kBuildConfiguration = "Release";
#endif
}
