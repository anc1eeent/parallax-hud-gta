# ParallaxHUD — Roadmap

A GTA 6-style user interface brought to the classic 3D-era GTA games (San Andreas → Vice City → III) as a single mod.

The project is released in versions. Each version is a GitHub [milestone](https://github.com/anc1eeent/parallax-hud-gta/milestones) and ends with a playable release. The next version is planned in detail; later ones stay a short list until their turn comes. There are no time estimates. How versions, branches and releases work is described in [CONTRIBUTING.md](../CONTRIBUTING.md).

---

## Decisions

**General**
- One codebase → one ASI per game (`ParallaxHUD.SA.asi`, `ParallaxHUD.VC.asi`, `ParallaxHUD.III.asi`), shipped together in a single ModLoader folder. Each ASI checks the game executable on startup and silently disables itself in the wrong game.
- Architecture: a **core** (rendering, palettes, animation, camera) plus a **game adapter** per game (reads game state for SA / VC / III).
- **San Andreas first**: menus → HUD → map, up to 1.0. Then Vice City and III.
- The UI, code, docs and issues are in **English**.

**HUD**
- Keep: health and armor bars, top compass, wanted stars (6), money (single amount), vehicle name, minimap with clock.
- Oxygen bar: shown **only underwater** (an SA mechanic).
- Drop GTA 6 mechanics that SA does not have: stamina, police-recognition icons under the wanted stars, bank balance, vehicle condition.
- Weapon and ammo display: decided in v0.3.

**Menu and map**
- The start screen sits over a live panorama of the game world (layout after the Red Dead Redemption 2 main menu); the pause menu follows the GTA 6 layout: a left panel over a blurred frame of the game. The game logo is sourced by the maintainer; only redistributable files go into the repository.
- Settings follow the GTA 6 settings screen (tabs, list, sliders, description panel, a control scheme preview with a keyboard and a mouse), keyboard first, over a green background in the spirit of the Definitive Edition menus, drawn by the mod.
- The map is one 3D scene: the camera tilts as you zoom in (2D → 2.5D → 3D), plus a "2D view" toggle.
- **Fog of war** is carried over — SA already tracks explored areas; we use the game's own data.
- Tabs above the map (character / Journal / Progress) come later.

**Principles**
- From GTA 6 we take concepts (layout, behavior, animation), not assets: own icons, OFL fonts, own colors.
- No game files are redistributed: the mod makes the 3D map on the player's PC from their own `gta3.img`. It needs no second program and no manual step for that.
- Made for single-player. On SA-MP servers the pause menu, the settings and the 3D map work too.

---

## v0.1: Menus

The GTA 6-style menus in San Andreas: start screen, settings and pause menu. The game keeps its own menu logic; the mod replaces the visuals. First public release.

Each part lands in one or more pull requests, merged with a merge commit.

**Part 1: start screen**

| Issue | Task |
|---|---|
| [#21][21] | Organize the roadmap and workflow around versions ✓ |
| [#22][22] | Write a log file ✓ |
| [#23][23] | Detect the game version and stay inactive on unsupported executables ✓ |
| [#37][37] | Research: live world panorama behind the start menu ✓ |
| [#26][26] | Draw 2D primitives on a virtual canvas ✓ |
| [#27][27] | Render text with a custom font ✓ |
| [#28][28] | Start screen over the running game ✓ |
| [#38][38] | Panorama camera: one view per menu item ✓ |
| [#42][42] | Panorama scenes: places, times of day and weather ✓ |
| [#39][39] | Start screen actions: Continue, Load Game, New Game, Options, Quit ✓ |

**Part 2: settings**

| Issue | Task |
|---|---|
| [#44][44] | Research: game settings — where they live, how they apply and save ✓ |
| [#45][45] | Design: settings screen ✓ |
| [#46][46] | UI components: tabs, list, slider, selector, scrolling ✓ |
| [#47][47] | Settings screen ✓ |
| [#48][48] | Settings: the game's options in the tabs, applied and saved ✓ |

**Part 3: pause menu**

| Issue | Task |
|---|---|
| [#24][24] | Research: how `CMenuManager` draws and handles the menus ✓ |
| [#25][25] | Design: menu mockups ✓ |
| [#31][31] | Replace the pause menu visuals ✓ |
| [#32][32] | Pause menu background: the game frame behind the menu ✓ |
| [#33][33] | Sub-pages open from the new menu and return to it ✓ |
| [#35][35] | Menu animations ✓ |
| [#55][55] | Delete saves on the Load Game screen ✓ |
| [#36][36] | Release v0.1 ✓ |

Map, Brief and Stats stay stock in this version.

---

## v0.2: 3D map

The map of San Andreas as one 3D scene in the style of GTA 6: flat from above, tilting into 2.5D and 3D while zooming in. The mod makes it on the player's PC from their own game files.

**Part 1: from game files to a scene**

| Issue | Task |
|---|---|
| [#58][58] | Research: map data and a first picture ✓ |
| [#61][61] | Read the game's archives and object placement ✓ |
| [#62][62] | Terrain and buildings as one clean mesh ✓ |
| [#63][63] | Tell surfaces apart: ground, rock, plots, buildings ✓ |
| [#64][64] | Roads with clean edges from the road network ✓ |
| [#65][65] | Water: sea, lakes, reservoirs and pools ✓ |
| [#66][66] | The scene file: tiles, levels of detail, size ✓ |
| [#67][67] | Bake the map on the player's PC ✓ |
| [#68][68] | Run the unit tests in CI ✓ |

**Part 2: the scene in the game**

| Issue | Task |
|---|---|
| [#69][69] | Design: the look of the map ✓ |
| [#70][70] | Draw the scene in the style of the mockups ✓ |
| [#71][71] | Camera: 2D, 2.5D and 3D ✓ |
| [#72][72] | The Map page opens our screen ✓ |

**Part 3: what lies on the map**

| Issue | Task |
|---|---|
| [#73][73] | Zone names and borders ✓ |
| [#74][74] | Blips and filters ✓ |
| [#75][75] | Waypoint and a route along the roads ✓ |
| [#76][76] | Fog of war ✓ |

**Part 4: release**

| Issue | Task |
|---|---|
| [#77][77] | Map: performance and compatibility |
| [#78][78] | Release v0.2 |

**After the release**

- v0.2.1: roads, walls and the coast on the map ✓
- v0.2.2: the mods of Mod Loader in the settings, and a start menu without the panorama ✓
- v0.2.3: support for SA-MP, fixes for Proper Shaders and mods for effects, and a map that can be drawn faster ✓

### v0.2.4: The whole menu

Nothing of the stock menu is left: every page has the look of the mod, and all of it works with a gamepad.

| Issue | Task |
|---|---|
| [#125][125] | Research: the pages of the menu that are still stock ✓ |
| [#126][126] | Design: mockups of the whole menu ✓ |
| [#127][127] | One place for keyboard, mouse and gamepad input ✓ |
| [#34][34] | Button prompts for Xbox and PlayStation ✓ |
| [#128][128] | Questions and messages in one style ✓ |
| [#129][129] | Tabs above the map ✓ |
| [#130][130] | Brief ✓ |
| [#131][131] | Stats ✓ |
| [#133][133] | Save Game in a safehouse ✓ |
| [#136][136] | The gamepad in Settings, Controls ✓ |
| [#135][135] | The map before the 3D map is ready ✓ |
| [#134][134] | A loading screen ✓ |
| [#132][132] | The CJ tab ✓ |
| [#139][139] | Brazilian Portuguese ✓ |
| [#137][137] | Test with real gamepads |
| [#138][138] | Release v0.2.4 ✓ |

**After the release**

- v0.2.5: an autosave, Turkish, and the icons of CLEO+ on the 3D map ✓
- v0.2.6: fixes for crashes with many mods: CLEO+ after the panorama, and Quit Game

---

## Later versions

- **v0.3: HUD and minimap** — health and armor, oxygen underwater, compass, wanted stars, money, vehicle and zone names; elements show when they matter and hide when idle; regional palettes; a minimap from the same scene as the map.
- **v1.0: San Andreas release** — HUD layout editor, compatibility testing with popular mods, performance, full documentation, publishing.

## Tooling

Picked up in the version that first needs it:

- CI: build Debug and Release (x86) on every push and pull request ([#49][49]) ✓
- Release workflow: a `v*` tag builds the zip and creates the GitHub Release ([#50][50]) ✓
- Pinning the plugin-sdk version for reproducible builds: it is a submodule in `third_party` ✓
- clang-format configuration.
- Unit tests for the code that makes the 3D map ([#68][68]) ✓
- Settings file for the options that the game doesn't have: `ParallaxHUD/settings.json` ✓
- Dear ImGui debug overlay.

## Backlog

- The mouse on the start screen and in the settings.
- Restyled game texts: help boxes, subtitles, mission objectives, notifications.
- Weapon and radio wheels — if we decide to port them.
- Detailed landmark buildings on the map.
- Time-of-day palette tint.
- **Vice City:** adapter, palettes, IMG v1 support in the baker, logo.
- **GTA III:** same.

[21]: https://github.com/anc1eeent/parallax-hud-gta/issues/21
[22]: https://github.com/anc1eeent/parallax-hud-gta/issues/22
[23]: https://github.com/anc1eeent/parallax-hud-gta/issues/23
[24]: https://github.com/anc1eeent/parallax-hud-gta/issues/24
[25]: https://github.com/anc1eeent/parallax-hud-gta/issues/25
[26]: https://github.com/anc1eeent/parallax-hud-gta/issues/26
[27]: https://github.com/anc1eeent/parallax-hud-gta/issues/27
[28]: https://github.com/anc1eeent/parallax-hud-gta/issues/28
[31]: https://github.com/anc1eeent/parallax-hud-gta/issues/31
[32]: https://github.com/anc1eeent/parallax-hud-gta/issues/32
[33]: https://github.com/anc1eeent/parallax-hud-gta/issues/33
[34]: https://github.com/anc1eeent/parallax-hud-gta/issues/34
[35]: https://github.com/anc1eeent/parallax-hud-gta/issues/35
[36]: https://github.com/anc1eeent/parallax-hud-gta/issues/36
[37]: https://github.com/anc1eeent/parallax-hud-gta/issues/37
[38]: https://github.com/anc1eeent/parallax-hud-gta/issues/38
[39]: https://github.com/anc1eeent/parallax-hud-gta/issues/39
[42]: https://github.com/anc1eeent/parallax-hud-gta/issues/42
[44]: https://github.com/anc1eeent/parallax-hud-gta/issues/44
[45]: https://github.com/anc1eeent/parallax-hud-gta/issues/45
[46]: https://github.com/anc1eeent/parallax-hud-gta/issues/46
[47]: https://github.com/anc1eeent/parallax-hud-gta/issues/47
[48]: https://github.com/anc1eeent/parallax-hud-gta/issues/48
[49]: https://github.com/anc1eeent/parallax-hud-gta/issues/49
[50]: https://github.com/anc1eeent/parallax-hud-gta/issues/50
[55]: https://github.com/anc1eeent/parallax-hud-gta/issues/55
[58]: https://github.com/anc1eeent/parallax-hud-gta/issues/58
[61]: https://github.com/anc1eeent/parallax-hud-gta/issues/61
[62]: https://github.com/anc1eeent/parallax-hud-gta/issues/62
[63]: https://github.com/anc1eeent/parallax-hud-gta/issues/63
[64]: https://github.com/anc1eeent/parallax-hud-gta/issues/64
[65]: https://github.com/anc1eeent/parallax-hud-gta/issues/65
[66]: https://github.com/anc1eeent/parallax-hud-gta/issues/66
[67]: https://github.com/anc1eeent/parallax-hud-gta/issues/67
[68]: https://github.com/anc1eeent/parallax-hud-gta/issues/68
[69]: https://github.com/anc1eeent/parallax-hud-gta/issues/69
[70]: https://github.com/anc1eeent/parallax-hud-gta/issues/70
[71]: https://github.com/anc1eeent/parallax-hud-gta/issues/71
[72]: https://github.com/anc1eeent/parallax-hud-gta/issues/72
[73]: https://github.com/anc1eeent/parallax-hud-gta/issues/73
[74]: https://github.com/anc1eeent/parallax-hud-gta/issues/74
[75]: https://github.com/anc1eeent/parallax-hud-gta/issues/75
[76]: https://github.com/anc1eeent/parallax-hud-gta/issues/76
[77]: https://github.com/anc1eeent/parallax-hud-gta/issues/77
[78]: https://github.com/anc1eeent/parallax-hud-gta/issues/78
[125]: https://github.com/anc1eeent/parallax-hud-gta/issues/125
[126]: https://github.com/anc1eeent/parallax-hud-gta/issues/126
[127]: https://github.com/anc1eeent/parallax-hud-gta/issues/127
[128]: https://github.com/anc1eeent/parallax-hud-gta/issues/128
[129]: https://github.com/anc1eeent/parallax-hud-gta/issues/129
[130]: https://github.com/anc1eeent/parallax-hud-gta/issues/130
[131]: https://github.com/anc1eeent/parallax-hud-gta/issues/131
[132]: https://github.com/anc1eeent/parallax-hud-gta/issues/132
[133]: https://github.com/anc1eeent/parallax-hud-gta/issues/133
[134]: https://github.com/anc1eeent/parallax-hud-gta/issues/134
[135]: https://github.com/anc1eeent/parallax-hud-gta/issues/135
[136]: https://github.com/anc1eeent/parallax-hud-gta/issues/136
[137]: https://github.com/anc1eeent/parallax-hud-gta/issues/137
[138]: https://github.com/anc1eeent/parallax-hud-gta/issues/138
[139]: https://github.com/anc1eeent/parallax-hud-gta/issues/139
