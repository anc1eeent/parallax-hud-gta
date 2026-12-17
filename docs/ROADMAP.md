# ParallaxHUD — Roadmap
 
A GTA 6-style user interface brought to the classic 3D-era GTA games (San Andreas → Vice City → III) as a single mod.
This document is the source for milestones and issues. There are no time estimates: we move in order, and every milestone ends with a working mod.
 
---
 
## Decisions
 
**General**
- One codebase → one ASI per game (`ParallaxHUD.SA.asi`, `ParallaxHUD.VC.asi`, `ParallaxHUD.III.asi`), shipped together in a single ModLoader folder. Each ASI checks the game executable on startup and silently disables itself in the wrong game.
- Architecture: a **core** (rendering, palettes, animation, camera) plus a **game adapter** per game (reads game state for SA / VC / III).
- **San Andreas first**: HUD → pause menu → map. Then the remaining menu tabs, then Vice City and III.
- The UI, code, docs and issues are in **English**.
- All repository actions (commits, PRs, issues, releases) are done by the maintainer.
 
**HUD**
- Keep: health and armor bars, top compass, wanted stars (6), money (single amount), vehicle name, minimap with clock.
- Oxygen bar: shown **only underwater** (an SA mechanic).
- Drop GTA 6 mechanics that SA does not have: stamina, police-recognition icons under the wanted stars, bank balance, vehicle condition.
- Weapon and ammo display: decided later (see M3).
 
**Menu and map**
- Pause menu follows the GTA 6 layout (left panel, blurred game background). The game logo is sourced by the maintainer; only redistributable files go into the repository.
- The map is one 3D scene: the camera tilts as you zoom in (2D → 2.5D → 3D), plus a "2D view" toggle.
- **Fog of war** is carried over — SA already tracks explored areas; we use the game's own data.
- Tabs above the map (character / Journal / Progress) come later.
 
**Principles**
- From GTA 6 we take concepts (layout, behavior, animation), not assets: own icons, OFL fonts, own colors.
- No game files are redistributed: the 3D map is baked on the player's PC from their own `gta3.img`.
- Single-player only.
 
---
 
## Workflow
 
- `main` is protected: every change goes through a pull request, merged with **squash** only.
- Branch names: `<type>/<issue>-<short-name>`, e.g. `chore/2-gitignore`, `docs/4-readme`.
- Commit messages and PR titles follow [Conventional Commits](https://www.conventionalcommits.org/): `feat:`, `fix:`, `docs:`, `chore:`, `ci:`, `refactor:`, `test:`.
- PR description: Summary, Changes, Testing, `Closes #N`.
 
## Labels
 
- **type:** `feature` · `research` · `design` · `bug` · `chore` · `ci` · `documentation`
- **area:** `core` · `render` · `hud` · `minimap` · `menu` · `map` · `baker` · `tests`
- **game:** `sa` · `vc` · `iii` · `all`
- **extra:** `compat` (compatibility with other mods)
 
---
 
## M0: Foundation
 
Goal: an empty but well-structured mod that builds in CI and writes a log.
 
- [x] Repository settings: ruleset on `main`, squash-only merges, auto-delete branches.
- [x] `.gitignore` for Visual Studio builds.
- [x] MIT license.
- [x] README.
- [x] Roadmap in `docs/`.
- [ ] `.editorconfig`: final newline, LF, indentation.
- [ ] Pull request and issue templates.
- [ ] `CONTRIBUTING.md`: workflow, branch names, Conventional Commits.
- [ ] Folder structure: `src/core`, `src/games/sa`, `tools/`, `assets/` (own assets only), `docs/`, `tests/`.
- [ ] [research] How plugin-sdk is pinned for builds (submodule vs. pinned clone).
- [ ] [research] MSVC v145 (VS 2026) availability on GitHub Actions runners.
- [ ] Third-party dependencies: Dear ImGui, GLM, nlohmann/json, FreeType, stb.
- [ ] clang-format configuration.
- [ ] Unit test project for game-independent code.
- [ ] CI: build Debug and Release (x86) on every push and PR.
- [ ] Release workflow: tag `v*` → zip with a ready ModLoader folder → GitHub Release.
- [ ] Game and version detection on startup.
- [ ] Logging to `ParallaxHUD.log`.
- [ ] Settings file `ParallaxHUD.json`.
- [ ] Game adapter interface + SA implementation.
- [ ] Dear ImGui debug overlay (DX9).
 
## M1: Design System
 
Goal: everything needed to build the HUD, menu and map without guessing. Work happens in Figma.
 
- [ ] Reference board (private, never committed).
- [ ] Color tokens and regional palettes (Los Santos, San Fierro, Las Venturas, desert/countryside).
- [ ] Typography (OFL fonts).
- [ ] Grid, safe zones and scaling rules.
- [ ] HUD icon set.
- [ ] Radar/map blip icon set (~60 SA blips).
- [ ] Map visual style.
- [ ] HUD mockups.
- [ ] Pause menu mockups.
- [ ] Map mockups (2D / 2.5D / 3D).
 
## M2: Render Core
 
Goal: the drawing toolkit the whole interface is built on.
 
- [ ] 2D primitives: rect, rounded rect, gradient, circle, anti-aliased line; batching.
- [ ] Textures and icon atlas (stb_image); asset export pipeline (SVG → PNG atlas).
- [ ] Text rendering with FreeType: glyph atlas, kerning, measuring, alignment, shadow/outline.
- [ ] Virtual canvas 1920×1080 scaled to any resolution; check with Widescreen Fix.
- [ ] Animation helpers: tweens, easing, fade/slide, timers.
- [ ] Palette system: zone → palette, smooth blending (unit-tested).
- [ ] D3D9 shader infrastructure: HLSL compilation, device state save/restore, device reset handling.
 
## M3: HUD (SA)
 
Goal: the GTA 6 HUD adapted to SA. **First public release candidate.**
 
- [ ] [research] Disabling the stock HUD without breaking game logic; old/new toggle for comparison.
- [ ] Health and armor bars (top left) with icons and damage flash.
- [ ] Oxygen bar, underwater only.
- [ ] Top compass: camera heading, cardinal directions, waypoint and mission markers.
- [ ] Wanted stars (6) with flashing while being searched.
- [ ] Money with change animation (+/−).
- [ ] Vehicle name card above the minimap when entering a vehicle.
- [ ] Zone / city name when entering an area.
- [ ] [design] Weapon and ammo display (always / on switch / on aim) — decision pending.
- [ ] Contextual visibility: elements appear on damage, aiming or value changes and hide when idle.
- [ ] Regional palette applied to the HUD with smooth transitions.
- [ ] Hide during cutscenes, menus and loading screens.
- [ ] Settings in JSON: scale, per-element toggles.
- [ ] [compat] Widescreen Fix, 4:3 / 16:9 / 21:9.
 
## M4: Minimap (SA, radar tiles for now)
 
Goal: the GTA 6 minimap. Later replaced by the 3D scene (M8).
 
- [ ] [research] Disabling the stock radar (`CRadar`).
- [ ] Rounded rectangle in the bottom left with a clock in the corner and an "N" marker.
- [ ] Radar tiles recolored by a shader to match the map style.
- [ ] Rotation with the camera; different zoom on foot and in vehicles.
- [ ] Blips: SA blip → our icon mapping, edge clamping, above/below indicator.
- [ ] Waypoint on the minimap.
 
## M5: Pause Menu (SA)
 
Goal: the GTA 6 pause menu. The game keeps its own menu logic; we replace the visuals.
 
- [ ] [research] `CMenuManager`: pages, input, draw order, what can be intercepted.
- [ ] Blurred background: capture the last frame + blur shader; static background for the start-up main menu.
- [ ] Left panel: logo slot, items with icons, gradient highlight on the selected item, animations.
- [ ] SA items: Map, Brief, Stats, Load Game, Options, Quit (final list follows the mockup).
- [ ] Input: keyboard, mouse, gamepad.
- [ ] Button prompts in the bottom right (keyboard / gamepad).
- [ ] Sub-pages (Options, Load) stay stock for now and open from the new menu.
 
## M6: Pause Map 2D (SA, radar tiles for now)
 
Goal: all map interaction. The picture is replaced by the 3D scene in M8.
 
- [ ] Intercept the map page → own screen.
- [ ] Pan and zoom (mouse, gamepad), center on player.
- [ ] Labels: large for city/county, small for zones (`CTheZones`), depending on zoom.
- [ ] Zone outline on zoom (SA zones are rectangles — account for it in design).
- [ ] Blips + left filter sidebar by category.
- [ ] Waypoint = native SA waypoint.
- [ ] Multiple custom markers with icons, stored per save slot.
- [ ] [research] Fog of war: where SA stores explored areas + rendering the fog.
- [ ] Zone chip under the cursor (bottom left), clock and money at the top, button prompts.
 
## M7: Map Baker (`tools/map-baker`)
 
Goal: turn the player's own game files into a lightweight 3D scene for the map and minimap.
 
- [ ] [research] Formats: IMG v2, IDE, IPL (text and binary), DFF, COL, `water.dat`, path nodes.
- [ ] IMG archive reader.
- [ ] IDE + IPL: objects, LOD links, placement.
- [ ] DFF: LOD model geometry.
- [ ] Terrain from COL or LOD ground models.
- [ ] Water from `water.dat`.
- [ ] Roads from path nodes (polylines with width).
- [ ] [research] Parks and beaches: ground classification (e.g. by radar tile colors).
- [ ] Mesh simplification, merging, chunking.
- [ ] Own output format with version and source checksum.
- [ ] Running on the player's PC: on first launch or as a separate exe; progress indicator.
- [ ] Unit tests on own synthetic files.
 
## M8: 3D Map Scene
 
Goal: the GTA 6 map (2D / 2.5D / 3D) and a minimap from the same mesh.
 
- [ ] Scene rendering with D3D9: flat colors, simple lighting, water, roads.
- [ ] Camera: top-down ↔ perspective, tilt bound to zoom, "2D view" lock.
- [ ] Smooth transitions and inertia.
- [ ] Ray picking: click → world coordinates for markers.
- [ ] Blips and labels in 3D (projection, occlusion).
- [ ] Fog of war in 3D.
- [ ] Performance: chunk culling, LOD, memory.
- [ ] Replace the 2D pause map with the 3D scene.
- [ ] Minimap from the same scene (top-down / slight tilt).
- [ ] Route planning: pathfinding over road nodes (see the GPS example in plugin-sdk), route line on map and minimap.
 
## M9: SA 1.0 Polish & Release
 
- [ ] HUD layout editor (ImGui), presets.
- [ ] [compat] Testing with popular mods.
- [ ] Performance profiling.
- [ ] Documentation: installation, screenshots, FAQ, CHANGELOG.
- [ ] Publishing (manual): LibertyCity, GTAForums, Nexus.
 
---
 
## Backlog
 
- Tabs above the map: character (CJ skills), Journal (Brief), Progress (Stats).
- Restyled menu sub-pages (Options, Load/Save).
- Restyled game texts: help boxes, subtitles, mission objectives, notifications.
- Weapon and radio wheels — if we decide to port them.
- Detailed landmark buildings on the map.
- Time-of-day palette tint.
- **Vice City:** adapter, palettes, IMG v1 support in the baker, logo.
- **GTA III:** same.