// ParallaxHUD for GTA San Andreas: plugin entry point.

#include <plugin.h>

#include "core/Log.h"
#include "core/Version.h"

namespace
{
    // Constructed when the game loads the ASI; registers the plugin's event handlers.
    class ParallaxHUD
    {
    public:
        ParallaxHUD()
        {
            parallax::log::Open("ParallaxHUD.log");
            parallax::log::Info("ParallaxHUD {} ({} build)", parallax::kVersion, parallax::kBuildConfiguration);
            parallax::log::Info("Game: GTA San Andreas");
        }
    };

    ParallaxHUD gParallaxHUD;
}
