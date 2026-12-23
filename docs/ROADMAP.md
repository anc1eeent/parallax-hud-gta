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
- Weapon and ammo display: decided in v0.2.

**Menu and map**
- The start screen sits over a live panorama of the game world (layout after the Red Dead Redemption 2 main menu); the pause menu follows the GTA 6 layout: a left panel over a blurred frame of the game. The game logo is sourced by the maintainer; only redistributable files go into the repository.
- Settings follow the GTA 6 settings screen (tabs, list, sliders, description panel), keyboard first, over a green background in the spirit of the Definitive Edition menus, drawn by the mod.
- The map is one 3D scene: the camera tilts as you zoom in (2D → 2.5D → 3D), plus a "2D view" toggle.
- **Fog of war** is carried over — SA already tracks explored areas; we use the game's own data.
- Tabs above the map (character / Journal / Progress) come later.

**Principles**
- From GTA 6 we take concepts (layout, behavior, animation), not assets: own icons, OFL fonts, own colors.
- No game files are redistributed: the 3D map is baked on the player's PC from their own `gta3.img`.
- Single-player only.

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
| [#39][39] | Start screen actions: Continue, Load Game, New Game, Options, Quit |

**Part 2: settings**

| Issue | Task |
|---|---|
| [#44][44] | Research: game settings — where they live, how they apply and save ✓ |
| [#45][45] | Design: settings screen ✓ |
| [#46][46] | UI components: tabs, list, slider, selector, scrolling |
| [#47][47] | Settings screen |
| [#48][48] | Settings: every game option in the tabs, applied and saved |

**Part 3: pause menu**

| Issue | Task |
|---|---|
| [#24][24] | Research: how `CMenuManager` draws and handles the menus ✓ |
| [#25][25] | Design: menu mockups ✓ |
| [#31][31] | Replace the pause menu visuals |
| [#32][32] | Pause menu background: the game frame behind the menu |
| [#33][33] | Sub-pages open from the new menu and return to it |
| [#34][34] | Button prompts |
| [#35][35] | Menu animations |
| [#36][36] | Release v0.1 |

Map, Brief, Stats, Load and the key binding page stay stock in this version.

---

## Later versions

- **v0.2: HUD** — health and armor, oxygen underwater, compass, wanted stars, money, vehicle and zone names; elements show when they matter and hide when idle; regional palettes.
- **v0.3: Minimap** — the new minimap on the game's radar tiles: rotation, zoom, blips, waypoint.
- **v0.4: Pause map** — own map screen: pan and zoom, zone labels, blips with category filters, custom markers, fog of war. Still on radar tiles.
- **v0.5: Map baker** — `tools/map-baker` turns the player's own game files into a lightweight 3D scene.
- **v0.6: 3D map** — the 2D / 2.5D / 3D map and the minimap rendered from that scene; route planning over road nodes.
- **v1.0: San Andreas release** — HUD layout editor, compatibility testing with popular mods, performance, full documentation, publishing.

## Tooling

Picked up in the version that first needs it:

- CI: build Debug and Release (x86) on every push and pull request ([#49][49]) ✓
- Release workflow: a `v*` tag builds the zip and creates the GitHub Release ([#50][50]).
- Pinning the plugin-sdk version for reproducible builds: it is a submodule in `third_party` ✓
- clang-format configuration.
- Unit tests for game-independent code.
- Settings file `ParallaxHUD.json`.
- Dear ImGui debug overlay.

## Backlog

- Tabs above the map: character (CJ skills), Journal (Brief), Progress (Stats).
- Mouse support on the start and settings screens ([#30][30]), and clicking other windows while a menu is open in windowed mode ([#53][53]).
- Restyled menu sub-pages (Load/Save, key bindings).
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
[30]: https://github.com/anc1eeent/parallax-hud-gta/issues/30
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
[53]: https://github.com/anc1eeent/parallax-hud-gta/issues/53
