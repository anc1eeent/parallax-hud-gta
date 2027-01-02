// ParallaxHUD for GTA San Andreas: plugin entry point.

#include <plugin.h>
#include <GameVersion.h>

#include "core/Crash.h"
#include "core/LoadedFiles.h"
#include "core/Log.h"
#include "core/Version.h"
#include "core/Watch.h"
#include "games/sa/Autosave.h"
#include "games/sa/Brief.h"
#include "games/sa/Brightness.h"
#include "games/sa/CleoPlusFix.h"
#include "games/sa/Diagnostics.h"
#include "games/sa/EffectsFix.h"
#include "games/sa/Fonts.h"
#include "games/sa/GameLoop.h"
#include "games/sa/GameStart.h"
#include "games/sa/GamepadPicture.h"
#include "games/sa/Icons.h"
#include "games/sa/KeyBindings.h"
#include "games/sa/KeyboardPicture.h"
#include "games/sa/LoadScreen.h"
#include "games/sa/Loading.h"
#include "games/sa/MenuKeys.h"
#include "games/sa/PageFade.h"
#include "games/sa/Panorama.h"
#include "games/sa/PauseMenu.h"
#include "games/sa/RadioPreview.h"
#include "games/sa/RenderTest.h"
#include "games/sa/Scenes.h"
#include "games/sa/SceneTools.h"
#include "games/sa/ScreenBackground.h"
#include "games/sa/SettingsScreen.h"
#include "games/sa/StartScreen.h"
#include "games/sa/StartupLoad.h"
#include "games/sa/VideoSettings.h"
#include "games/sa/map/MapBaking.h"
#include "games/sa/map/MapScreen.h"
#include "games/sa/map/ServerZones.h"

namespace
{
    // Constructed when the game loads the ASI; registers the plugin's event handlers.
    class ParallaxHUD
    {
    public:
        ParallaxHUD()
        {
            parallax::log::Open("ParallaxHUD.log");
            parallax::log::Info("ParallaxHUD {} ({}, {}), made on {}", parallax::kVersion, parallax::kBuild,
                                parallax::kBuildConfiguration, parallax::BuildTimeOf(this));
            parallax::crash::Install();
            parallax::sa::diagnostics::WriteBeginning();
            parallax::log::Info("Game: {}", plugin::GetGameVersionName());

            // The mod's hooks target the memory addresses of one specific executable. On any other
            // executable they would overwrite unrelated code, so the mod stays inactive there.
            // The supported versions come from the PLUGIN_SGV_* definitions in the project file.
            if (!plugin::IsSupportedGameVersion())
            {
                parallax::log::Warning("This game version is not supported. ParallaxHUD requires GTA SA 1.0 US "
                                       "and stays inactive. A downgrader can convert the game to 1.0 US.");
                return;
            }
            isInstalled_ = true;

            // Hooks and event handlers are installed from here on, only on a supported executable.
            // The keyboard and the gamepad are read at the start of every frame, before the game reads its own keys, so
            // the game's menus and all the mod's screens see the same presses in the same frame.
            parallax::watch::Start();
            parallax::sa::game_loop::Install();
            parallax::sa::diagnostics::Install();
            parallax::sa::game_loop::BeforeFrame("reading the keys and the gamepad", &parallax::sa::menu_keys::Update);
            parallax::sa::brightness::Install();
            parallax::sa::effects_fix::Install();
            parallax::sa::cleo_plus_fix::Install();
            parallax::sa::fonts::Install();
            parallax::sa::icons::Install();
            parallax::sa::scenes::Install();
            parallax::sa::panorama::Install();
            parallax::sa::game_start::Install();
            parallax::sa::startup::Install();
            parallax::sa::screen_background::Install();
            parallax::sa::load_screen::Install();
            parallax::sa::loading::Install();
            parallax::sa::start_screen::Install();
            parallax::sa::radio_preview::Install();
            parallax::sa::key_bindings::Install();
            parallax::sa::keyboard_picture::Install();
            parallax::sa::gamepad_picture::Install();
            parallax::sa::settings_screen::Install();
            parallax::sa::video_settings::Install();
            parallax::sa::map_baking::Install();
            parallax::sa::map_screen::Install();
            parallax::sa::server_zones::Install();
            parallax::sa::brief::Install();
            parallax::sa::page_fade::Install();
            parallax::sa::pause_menu::Install();
            parallax::sa::autosave::Install();
#if defined(DEBUG)
            parallax::sa::render_test::Install();
            parallax::sa::scene_tools::Install();
#endif

            parallax::log::Info("Started");
        }

        // Windows takes the mod away with the game.
        ~ParallaxHUD()
        {
            parallax::crash::OnProgramEnds(!isInstalled_ || parallax::sa::game_loop::HasClosed());
            parallax::crash::StopListening();
        }

        ParallaxHUD(const ParallaxHUD&) = delete;
        ParallaxHUD& operator=(const ParallaxHUD&) = delete;

    private:
        bool isInstalled_ = false;
    };

    ParallaxHUD gParallaxHUD;
}
