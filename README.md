<h1 align="center">
  <img src="docs/images/logo.png" alt="ParallaxHUD" width="600">
</h1>

<p align="center">
  A GTA 6-style user interface for the classic 3D-era GTA games, starting with <b>GTA San Andreas</b>.
</p>

<p align="center">
  <a href="https://github.com/anc1eeent/parallax-hud-gta/actions/workflows/build.yml"><img src="https://github.com/anc1eeent/parallax-hud-gta/actions/workflows/build.yml/badge.svg" alt="Build"></a>
</p>

<p align="center">
  <b><a href="https://github.com/anc1eeent/parallax-hud-gta/releases">Download the latest version</a></b>
  &nbsp;·&nbsp; <a href="#installation">Installation</a>
  &nbsp;·&nbsp; <a href="CHANGELOG.md">Changelog</a>
  &nbsp;·&nbsp; <a href="docs/ROADMAP.md">Roadmap</a>
</p>

<img src="docs/images/map.jpg" alt="Las Venturas on the 3D map: casinos as plain blue buildings, with icons and names" width="100%">

## The 3D map

The whole state in the style of GTA 6: flat from above, tilting into streets and towers as you zoom in. The mod makes it on your PC, from your own copy of the game.

- **Icons** for every kind of place, and an index that flies to the one you choose
- **A route** along the roads to your waypoint, with its length
- **Names** of cities and districts, in the language of the game
- **Gang territories**, shown or hidden with one key
- **Fog** over the places where you have never been
- **Faster on slow video cards** with a lower **Map Resolution** in Settings, Graphics

<img src="docs/images/map-route.jpg" alt="Los Santos from above, with a route from Jefferson to Mulholland" width="100%">

## The menus

The game starts with a live view of San Andreas. With a save, it is the town where you saved, at the same time of day and in the same weather. If you like it plainer and faster, **Start Menu** in Settings, Game replaces the view with a calm green background.

<img src="docs/images/start-screen.jpg" alt="The start screen: a live view of Grove Street with the title and three key prompts" width="100%">

The pause menu is a side panel over a blurred frame of the game, and Load Game shows the mission, the progress and a picture for each save. The settings have the game's options in one place, and keys are changed right on a picture of a keyboard and a mouse. With [Mod Loader](https://github.com/thelink2012/modloader) they also list your mods, and each can be turned on and off there.

<p align="center">
  <img src="docs/images/pause-menu.jpg" alt="The pause menu: a green side panel over a blurred frame of the game" width="49%">
  <img src="docs/images/settings-controls.jpg" alt="The Controls tab: a keyboard and a mouse with the keys in use marked by color" width="49%">
</p>

Everything is in the game's five languages, English, French, German, Italian and Spanish, and also in Ukrainian, Russian, Brazilian Portuguese and Turkish: Settings, Language, **Menu Language**.

CJ, Brief and Stats are tabs next to the map: CJ himself as he looks now, everything people have said and missions have asked for, and the statistics with bars for the skills. Loading a game shows where you are going and what happened there last. Saving in a safehouse has the same look as Load Game. If you like, the game also saves itself after missions, into a place of its own: Settings, Game, **Autosave**. The whole menu works with a gamepad, and the prompts show the buttons of an Xbox or a PlayStation one.

A new HUD and a minimap come in version 0.3: see the [roadmap](docs/ROADMAP.md). Vice City and GTA III follow San Andreas.

## Installation

You need GTA San Andreas **1.0 US**. With any other version the mod stays off, and the game runs as before.

1. Download `ParallaxHUD-v….zip` from [Releases](https://github.com/anc1eeent/parallax-hud-gta/releases).
2. Install it one of two ways:
   - **With [Mod Loader](https://github.com/thelink2012/modloader):** unpack the archive into the game folder.
   - **With an ASI loader only:** copy the contents of `modloader/ParallaxHUD` from the archive into the game's `scripts` folder.
3. Start the game.

**At the first start** the mod makes the 3D map from your game files, once and in the background. You can play meanwhile: a thin bar shows the progress, and the map is a flat one until the new one is ready. It takes from half a minute to a few minutes, and 136 MB on the disk.

**To update,** unpack the new version over the old one. Your own keys are kept. If the new version makes a better map, it is made again.

**To remove the mod,** delete `ParallaxHUD.SA.asi` and the `ParallaxHUD` folder next to it. Settings and keys you changed stay in the game: to go back to the original ones, choose **Restore All** in the settings first.

**If something goes wrong,** [open an issue](https://github.com/anc1eeent/parallax-hud-gta/issues/new/choose) and attach `ParallaxHUD.log`, which is next to `ParallaxHUD.SA.asi`. After a crash, start the game once more and attach `ParallaxHUD.crash.log` too: it says where the game crashed, and which mods were there.

## Controls in the menus

The keys for each screen are shown at the bottom right.

| Keyboard | Xbox | PlayStation | What it does |
|---|---|---|---|
| **↑ ↓** | D-pad, left stick | D-pad, left stick | Choose a line |
| **← →** | D-pad, left stick | D-pad, left stick | Change an option |
| **Enter** | **A** | **Cross** | Open or apply |
| **Backspace**, **Esc** | **B** | **Circle** | Back |
| **Q**, **E** | **LB**, **RB** | **L1**, **R1** | Previous and next tab |
| **Page Up**, **Page Down**, wheel | right stick | right stick | Scroll |
| **Del** | **X** | **Square** | Delete a save, clear a key, or restore the defaults of a tab |
| **R** | **Y** | **Triangle** | Restore all settings |
| **+ −** | **LT**, **RT** | **L2**, **R2** | Priority of a mod |
| **Esc** in the game | **Start** | **Start** | Open the pause menu |

The mouse works in the pause menu, on its tabs and on the map. On the CJ tab, **Z** and **X** or the right stick turn CJ round.

The mod finds gamepads of the Xbox kind, DualShock 4 and DualSense by itself, and also everything that Steam Input, DS4Windows or GInput pass on. Settings, Controls, **Button Icons** chooses which buttons the prompts show. For playing, not only for the menus, the mod [GInput](https://cookieplmonster.github.io/mods/gta-sa/#ginput) is worth having: the game itself barely knows gamepads.

### On the map

| Keyboard | Mouse | Gamepad | What it does |
|---|---|---|---|
| **W A S D**, arrows | drag | left stick | Move |
| **+ −**, **Page Up**, **Page Down** | wheel | right stick, **LT**, **RT** | Zoom |
| **Z**, **X** | drag with the right button | right stick | Turn |
| **T** | | press the right stick | 2D or 3D view |
| **C** | | press the left stick | Go to the player |
| **Enter** | click | **X** | Set or remove the waypoint |
| **Tab** | click on an icon at the left | D-pad | Index of all places |
| **G** | | **Y** | Hide or show gang territories |

## Principles

- GTA 6 inspires the layout and behavior. Icons, fonts and colors are original — no GTA 6 assets are used.
- No game files are redistributed. The 3D map is made on the player's PC from their own copy of the game.
- Made for single-player. The pause menu, the settings and the 3D map also work on SA-MP servers; some servers forbid mods, so read their rules first.

## Building

### Requirements

- Windows with Visual Studio 2026 and the **Desktop development with C++** workload (MSVC v145)
- GTA San Andreas 1.0 US for testing, with an ASI loader

[plugin-sdk](https://github.com/DK22Pac/plugin-sdk) is a submodule, so there is nothing to install for it.

### Environment variables

| Variable | Points to |
|---|---|
| `PLUGIN_SDK_DIR` | `third_party\plugin-sdk` in the repository, as a full path |
| `GTA_SA_DIR` | the game folder used for testing |
| `GTA_SAMP_DIR` | another copy of the game with SA-MP, only for the **SAMP** configuration |

### Steps

1. Clone the repository together with the submodule:
   ```
   git clone --recurse-submodules https://github.com/anc1eeent/parallax-hud-gta.git
   ```
2. In the repository folder, generate the plugin-sdk projects:
   ```
   third_party\plugin-sdk\tools\premake\premake5.exe vs2026 --file=third_party\plugin-sdk\tools\premake\premake5.lua
   ```
3. Open `third_party\plugin-sdk\plugin_sa\Plugin_SA.vcxproj` and build it for **Win32** in both the **zDebug** and **Release** configurations. This produces `Plugin_d.lib` and `Plugin.lib` in `output\lib`.
4. Open `ParallaxHUD.slnx` in the same Visual Studio, select **Debug | x86** and build. The ASI is written to `bin\Debug` and copied to `%GTA_SA_DIR%\scripts`, together with the mod's files from `assets` (into `scripts\ParallaxHUD`); **F5** starts the game with the debugger attached.

The **SAMP** configuration is the Release build for a copy of the game with SA-MP: it is copied to `%GTA_SAMP_DIR%\scripts`, and **F5** starts `samp.exe`.

## Roadmap

See [docs/ROADMAP.md](docs/ROADMAP.md).

## Author

ParallaxHUD is made by **Ivan Fedorchuk**: [GitHub](https://github.com/anc1eeent) · [LibertyCity](https://libertycity.net/user/Ivan+Fedorchuk/)

## Use of AI

Most of the code and documentation is written with [Claude](https://claude.com), an AI assistant. Ivan Fedorchuk decides what the mod does and how it looks, tests it in the game, and is responsible for every release.

If you use AI for a contribution, see [CONTRIBUTING.md](CONTRIBUTING.md#use-of-ai).

## License

[MIT](LICENSE). plugin-sdk is licensed under zlib.

### Third-party

| Component | Author | License |
|---|---|---|
| [Rethink Sans](https://github.com/hans-thiessen/Rethink-Sans) font | The Rethink Sans Project Authors | [SIL OFL 1.1](assets/fonts/RethinkSans/OFL.txt) |
| [Saira ExtraCondensed](https://github.com/Omnibus-Type/Saira) font | The Saira Project Authors | [SIL OFL 1.1](assets/fonts/SairaExtraCondensed/OFL.txt) |
| [Wix Madefor Text](https://github.com/wix/wixmadefor) font, for Cyrillic names | The Wix Madefor Project Authors | [SIL OFL 1.1](assets/fonts/WixMadeforText/OFL.txt) |
| [Sofia Sans Extra Condensed](https://github.com/lettersoup/Sofia-Sans) font, for Cyrillic names | The Sofia Sans Project Authors | [SIL OFL 1.1](assets/fonts/SofiaSansExtraCondensed/OFL.txt) |
| Picture of the Xbox gamepad, from the [Gamepad Asset Pack](https://github.com/AL2009man/Gamepad-Asset-Pack), without its logos | Al. Lopez (AL2009man) | [MIT](assets/ui/input/gamepad-xbox.LICENSE.txt) |
| Outline of the PlayStation gamepad, after [Input Prompts](https://kenney.nl/assets/input-prompts) | Kenney | [CC0](https://creativecommons.org/publicdomain/zero/1.0/) |
| Turkish translation, the table of letters in Turkish games, and the repair for a crash in CLEO+ | Zifir ([sdksahintr-lab](https://github.com/sdksahintr-lab)) | [MIT](LICENSE) |
| [stb_truetype, stb_rect_pack, stb_image](https://github.com/nothings/stb) | Sean Barrett | [Public domain or MIT](third_party/stb/LICENSE) |
| [JSON for Modern C++](https://github.com/nlohmann/json) | Niels Lohmann | [MIT](third_party/nlohmann/LICENSE.MIT) |
| [meshoptimizer](https://github.com/zeux/meshoptimizer) | Arseny Kapoulkine | [MIT](third_party/meshoptimizer/LICENSE.md) |
| [Clipper2](https://github.com/AngusJohnson/Clipper2) | Angus Johnson | [Boost](third_party/clipper2/LICENSE) |
| [doctest](https://github.com/doctest/doctest), only for the tests | Viktor Kirilov | [MIT](third_party/doctest/LICENSE.txt) |

## Contributing

See [CONTRIBUTING.md](CONTRIBUTING.md).

## Disclaimer

Grand Theft Auto and GTA are trademarks of Take-Two Interactive Software. This project is not affiliated with or endorsed by Rockstar Games or Take-Two Interactive.
