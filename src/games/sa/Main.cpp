// ParallaxHUD for GTA San Andreas: plugin entry point.

#include <plugin.h>
#include <CMessages.h>
#include <CTimer.h>

namespace
{
    // Constructed when the game loads the ASI; registers the plugin's event handlers.
    class ParallaxHUD
    {
    public:
        ParallaxHUD()
        {
#ifdef _DEBUG
            // Debug builds confirm on screen that the plugin was loaded. The message is re-added
            // every frame for the first seconds of play, so a fade-in or a cleared queue can't hide it.
            plugin::Events::gameProcessEvent += []
            {
                constexpr unsigned int kShowForMs = 8000;
                static bool started = false;
                static unsigned int startTime = 0;

                if (!started)
                {
                    started = true;
                    startTime = CTimer::m_snTimeInMilliseconds;
                }

                if (CTimer::m_snTimeInMilliseconds - startTime < kShowForMs)
                {
                    CMessages::AddMessageJumpQ("ParallaxHUD loaded (Debug build)", 100, 0, false);
                }
            };
#endif
        }
    };

    ParallaxHUD gParallaxHUD;
}
