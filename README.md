<h1 align="center">
  <img src="docs/images/logo.png" alt="ParallaxHUD" width="600">
</h1>

[![Build](https://github.com/anc1eeent/parallax-hud-gta/actions/workflows/build.yml/badge.svg)](https://github.com/anc1eeent/parallax-hud-gta/actions/workflows/build.yml)

A GTA 6-style user interface for the classic 3D-era GTA games — starting with **GTA San Andreas**.

> **Status:** early development. There is nothing to install yet.

## What it is

ParallaxHUD replaces the game's interface with a single design system:

- **HUD** — health, armor, compass, wanted level, money and vehicle name, shown when they matter and hidden when they don't.
- **Minimap** — redesigned in the same style.
- **Pause menu** — a side panel over a blurred frame of the game.
- **Map** — a 3D scene that tilts from 2D to 2.5D and 3D as you zoom in, with fog of war, custom markers and route planning.
- **Regional palettes** — the interface colors shift between Los Santos, San Fierro, Las Venturas and the countryside.

San Andreas comes first; Vice City and GTA III follow.

## Principles

- GTA 6 inspires the layout and behavior. Icons, fonts and colors are original — no GTA 6 assets are used.
- No game files are redistributed. The 3D map is built on the player's PC from their own copy of the game.
- Single-player only.

## Building

### Requirements

- Windows with Visual Studio 2026 and the **Desktop development with C++** workload (MSVC v145)
- [plugin-sdk](https://github.com/DK22Pac/plugin-sdk), with the San Andreas library built
- GTA San Andreas 1.0 US for testing, with an ASI loader

### Environment variables

| Variable | Points to |
|---|---|
| `PLUGIN_SDK_DIR` | the plugin-sdk folder |
| `GTA_SA_DIR` | the game folder used for testing |

### Steps

1. Set up plugin-sdk with its `installer-launcher.exe`, open `plugin.slnx` and build the `Plugin_SA` project in both the **zDebug** and **Release** configurations. This produces `Plugin_d.lib` and `Plugin.lib` in `output\lib`.
2. Open `ParallaxHUD.slnx` and select the **Debug | x86** configuration.
3. Build. The ASI is written to `bin\Debug` and copied to `%GTA_SA_DIR%\scripts`, together with the mod's files from `assets` (into `scripts\ParallaxHUD`); **F5** starts the game with the debugger attached.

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

## Contributing

See [CONTRIBUTING.md](CONTRIBUTING.md).

## Disclaimer

Grand Theft Auto and GTA are trademarks of Take-Two Interactive Software. This project is not affiliated with or endorsed by Rockstar Games or Take-Two Interactive.
