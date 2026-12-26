<h1 align="center">
  <img src="docs/images/logo.png" alt="ParallaxHUD" width="600">
</h1>

[![Build](https://github.com/anc1eeent/parallax-hud-gta/actions/workflows/build.yml/badge.svg)](https://github.com/anc1eeent/parallax-hud-gta/actions/workflows/build.yml)

A GTA 6-style user interface for the classic 3D-era GTA games — starting with **GTA San Andreas**.

**[Download the latest version](https://github.com/anc1eeent/parallax-hud-gta/releases)** · [Changelog](CHANGELOG.md) · [Roadmap](docs/ROADMAP.md)

![The start screen: a live view of Grove Street with the title and three key prompts](docs/images/start-screen.jpg)

| Pause menu | Controls | Settings |
|---|---|---|
| ![The pause menu: a green side panel over a blurred frame of the game](docs/images/pause-menu.jpg) | ![The Controls tab: a keyboard and a mouse with the keys in use marked by color](docs/images/settings-controls.jpg) | ![The Display tab: a list of options with a description on the right](docs/images/settings-display.jpg) |

## What it does

Version 0.1 replaces the menus of San Andreas:

- **Start screen** — a live view of San Andreas instead of the old menu. With a save, it shows the town where you saved, at the time and in the weather of the save.
- **Load Game** — the mission, progress, date, town and a picture for each save.
- **Pause menu** — a side panel over a blurred frame of the game.
- **Settings** — the game's options in one screen, with a description for each.
- **Controls** — every key on a picture of a keyboard and a mouse, changed right there, with four ready schemes.
- **Five languages** — English, French, German, Italian and Spanish, following the game.

Map, Brief, Stats and the page for saving the game still look as in the original. A 3D map, a new HUD and a minimap come in later versions: see the [roadmap](docs/ROADMAP.md). Vice City and GTA III follow San Andreas.

## Installation

You need GTA San Andreas **1.0 US**. With any other version the mod stays off, and the game runs as before.

1. Download `ParallaxHUD-v….zip` from [Releases](https://github.com/anc1eeent/parallax-hud-gta/releases).
2. Install it one of two ways:
   - **With [Mod Loader](https://github.com/thelink2012/modloader):** unpack the archive into the game folder.
   - **With an ASI loader only:** copy the contents of `modloader/ParallaxHUD` from the archive into the game's `scripts` folder.
3. Start the game.

**To update,** unpack the new version over the old one. Your own keys are kept.

**To remove the mod,** delete `ParallaxHUD.SA.asi` and the `ParallaxHUD` folder next to it. Settings and keys you changed stay in the game: to go back to the original ones, choose **Restore All** in the settings first.

**If something goes wrong,** [open an issue](https://github.com/anc1eeent/parallax-hud-gta/issues/new/choose) and attach `ParallaxHUD.log`, which is next to `ParallaxHUD.SA.asi`.

## Controls in the menus

The keys for each screen are shown at the bottom right.

| Key | What it does |
|---|---|
| **↑ ↓** | Choose a line |
| **← →** | Change an option |
| **Enter** | Open or apply |
| **Backspace**, **Esc** | Back |
| **Q**, **E** | Previous and next settings tab |
| **Del** | Restore the defaults of a tab, clear a key, or delete a save |

The mouse and the gamepad work in the pause menu only.

## Principles

- GTA 6 inspires the layout and behavior. Icons, fonts and colors are original — no GTA 6 assets are used.
- No game files are redistributed. The future 3D map will be built on the player's PC from their own copy of the game.
- Single-player only.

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

## Roadmap

See [docs/ROADMAP.md](docs/ROADMAP.md).

## License

[MIT](LICENSE). plugin-sdk is licensed under zlib.

### Third-party

| Component | Author | License |
|---|---|---|
| [Rethink Sans](https://github.com/hans-thiessen/Rethink-Sans) font | The Rethink Sans Project Authors | [SIL OFL 1.1](assets/fonts/RethinkSans/OFL.txt) |
| [Saira ExtraCondensed](https://github.com/Omnibus-Type/Saira) font | The Saira Project Authors | [SIL OFL 1.1](assets/fonts/SairaExtraCondensed/OFL.txt) |
| [stb_truetype, stb_rect_pack, stb_image](https://github.com/nothings/stb) | Sean Barrett | [Public domain or MIT](third_party/stb/LICENSE) |
| [JSON for Modern C++](https://github.com/nlohmann/json) | Niels Lohmann | [MIT](third_party/nlohmann/LICENSE.MIT) |
| [meshoptimizer](https://github.com/zeux/meshoptimizer) | Arseny Kapoulkine | [MIT](third_party/meshoptimizer/LICENSE.md) |
| [Clipper2](https://github.com/AngusJohnson/Clipper2) | Angus Johnson | [Boost](third_party/clipper2/LICENSE) |
| [doctest](https://github.com/doctest/doctest), only for the tests | Viktor Kirilov | [MIT](third_party/doctest/LICENSE.txt) |

## Contributing

See [CONTRIBUTING.md](CONTRIBUTING.md).

## Disclaimer

Grand Theft Auto and GTA are trademarks of Take-Two Interactive Software. This project is not affiliated with or endorsed by Rockstar Games or Take-Two Interactive.
