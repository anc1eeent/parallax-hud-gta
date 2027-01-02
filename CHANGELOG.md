# Changelog

Every released version of ParallaxHUD. Version numbers follow [Semantic Versioning](https://semver.org/).

## 0.2.6

Crashes that players with many mods reported after 0.2.5, in [#140](https://github.com/anc1eeent/parallax-hud-gta/issues/140) and [#154](https://github.com/anc1eeent/parallax-hud-gta/issues/154).

### Installation

You need GTA San Andreas **1.0 US**. With any other version the mod stays off and says so in `ParallaxHUD.log`.

- **With [Mod Loader](https://github.com/thelink2012/modloader):** unpack the archive into the game folder.
- **With an ASI loader only:** copy the contents of `modloader/ParallaxHUD` from the archive into the game's `scripts` folder.

**To update,** unpack the archive over the old version. Your keys and settings are kept, and after 0.2.1 or later the 3D map is not made again.

### Fixed

- With the panorama behind the start menu, scripts of CLEO began twice: once in the world of the panorama, and again in your game. What was left of the first time could crash the game inside CLEO+ while you walked or drove around, for example at `0x5D973A`. Now they begin only in your game, as they do with the simple start menu. ([#140](https://github.com/anc1eeent/parallax-hud-gta/issues/140), [#154](https://github.com/anc1eeent/parallax-hud-gta/issues/154))
- Quit Game could crash at `0x745AA5` or in `ntdll.dll`, when another mod had written over the game's list of resolutions. The mod looks at the list first now, also in Settings. ([#140](https://github.com/anc1eeent/parallax-hud-gta/issues/140))
- With mods that let the game skip its shutdown, such as MixSets, ParallaxHUD didn't free its textures on the way out.

### Known issues

- The [known issues of 0.2.4](https://github.com/anc1eeent/parallax-hud-gta/releases/tag/v0.2.4) are still open, except for the icons of More Radar Icons.

Thanks to **Zifir** ([sdksahintr-lab](https://github.com/sdksahintr-lab)), who tested 0.2.5 with both start menus and found out that only the panorama crashes, and to [N0tChar](https://github.com/N0tChar) for the report.

## 0.2.5

The game can save itself, the menus speak Turkish, and the icons of More Radar Icons are on the 3D map. Two crashes are repaired too. Most of it was asked for in one long report, [#140](https://github.com/anc1eeent/parallax-hud-gta/issues/140).

### Installation

You need GTA San Andreas **1.0 US**. With any other version the mod stays off and says so in `ParallaxHUD.log`.

- **With [Mod Loader](https://github.com/thelink2012/modloader):** unpack the archive into the game folder.
- **With an ASI loader only:** copy the contents of `modloader/ParallaxHUD` from the archive into the game's `scripts` folder.

**To update,** unpack the archive over the old version. Your keys and settings are kept, and after 0.2.1 or later the 3D map is not made again.

### Added

- **Autosave** in Settings, Game: after missions, or also every 5, 10 or 30 minutes. It is off at first. The game waits until you stand in the street and nothing is going on. The autosave has its own file, `GTASAsf9.b`, and its own row in Load Game, so your eight slots are never touched. ([#147](https://github.com/anc1eeent/parallax-hud-gta/issues/147))
- **Turkish** in Settings, Language, Menu Language. If a translation has made the game itself Turkish, the mod follows by itself and shows its letters. Corrections are welcome.
- **Icons of More Radar Icons** and of other scripts that add them with CLEO+: they are on the 3D map and in its index.

### Changed

- **Settings:** Display is called **Game** now and has the autosave, the interface and the gallery. Resolution, Brightness and Widescreen are in **Graphics**.

### Fixed

- Loading another save could crash the game at `0x749B7B` together with mods that draw effects, such as HeatDistortion.
- Quit Game could end with an error of Windows about memory that "could not be read".
- With GInput, Start on the gamepad didn't open the pause menu. ([#150](https://github.com/anc1eeent/parallax-hud-gta/issues/150))
- A crash in CLEO+ while it draws something that a script has attached to a person or an object, and whose model is gone. The mod hides it now and writes a line into `ParallaxHUD.log`. ([#151](https://github.com/anc1eeent/parallax-hud-gta/issues/151))
- The route on the map went straight across the country from places next to a path over a field that no road leads to. Now it begins at the nearest road that leads on.

### Known issues

- The icons of CLEO+ and the repair of its crash need the version of it from September 2023. With another one they are left out, and `ParallaxHUD.log` says so.
- In games with very many mods there were crashes whose cause isn't known yet: in the settings with **Q** and **E**, and in Proper Streaming after leaving a building. If you see one, please send `ParallaxHUD.crash.log`: [#140](https://github.com/anc1eeent/parallax-hud-gta/issues/140).
- The [known issues of 0.2.4](https://github.com/anc1eeent/parallax-hud-gta/releases/tag/v0.2.4) are still open, except for the icons of More Radar Icons.

Thanks to **Zifir** ([sdksahintr-lab](https://github.com/sdksahintr-lab)) for the Turkish translation, for the first versions of the autosave, of the icons and of the repair for CLEO+, and for all the reports and logs. Thanks to [Abhi-nax](https://github.com/Abhi-nax/parallax-hud-gta), whose fork had an autosave and these icons early too.

## 0.2.4

The whole menu: every page of the pause menu has the look of the mod now, and all of it works with a gamepad.

### Installation

You need GTA San Andreas **1.0 US**. With any other version the mod stays off and says so in `ParallaxHUD.log`.

- **With [Mod Loader](https://github.com/thelink2012/modloader):** unpack the archive into the game folder.
- **With an ASI loader only:** copy the contents of `modloader/ParallaxHUD` from the archive into the game's `scripts` folder.

**To update,** unpack the archive over the old version. Your keys and settings are kept, and after 0.2.1 or later the 3D map is not made again.

### Added

- **Gamepads:** the start screen, the pause menu, the settings and the map work with one, and the prompts show its buttons as soon as you touch it. **Button Icons** in Settings, Controls chooses between Xbox and PlayStation. ([#127](https://github.com/anc1eeent/parallax-hud-gta/issues/127), [#34](https://github.com/anc1eeent/parallax-hud-gta/issues/34), [#136](https://github.com/anc1eeent/parallax-hud-gta/issues/136))
- **Tabs above the map:** CJ, Map, Brief and Stats. **Q** and **E** go through them, or LB and RB. ([#129](https://github.com/anc1eeent/parallax-hud-gta/issues/129))
- **CJ** shows him as he looks now, in his clothes, with his respect, muscle, fat and more. **Z** and **X** turn him round. ([#132](https://github.com/anc1eeent/parallax-hud-gta/issues/132))
- **Brief** keeps the last 100 texts: what people said, what missions asked for, and the help texts. ([#130](https://github.com/anc1eeent/parallax-hud-gta/issues/130))
- **Stats** has all 232 statistics of the game, with an overview and bars for the skills. ([#131](https://github.com/anc1eeent/parallax-hud-gta/issues/131))
- **Saving in a safehouse** looks like Load Game, asks before it replaces a save, and warns you if you used cheats. ([#133](https://github.com/anc1eeent/parallax-hud-gta/issues/133))
- **A loading screen** with the place, the mission and what it is about, in place of the black screen. ([#134](https://github.com/anc1eeent/parallax-hud-gta/issues/134))
- **A flat map** until the 3D map is ready, with a card that says how far it is. The 3D map then takes its place by itself. ([#135](https://github.com/anc1eeent/parallax-hud-gta/issues/135))
- **Brazilian Portuguese** in Settings, Language, Menu Language. A player from Brazil asked for it. Corrections are welcome. ([#139](https://github.com/anc1eeent/parallax-hud-gta/issues/139))

### Changed

- On the map **Z** and **X** turn the camera now, because **Q** and **E** change the tab.
- The pages of the menu melt into each other. Before, some of them flashed.
- All questions, such as "Quit to Desktop?", have the same look, in a panel at the bottom. ([#128](https://github.com/anc1eeent/parallax-hud-gta/issues/128))
- **The log says much more,** so that bugs are easier to find: which mods are in the game, what happened in it, and after a crash the file and the place where it was. The log of a crash is kept as `ParallaxHUD.crash.log` when you start the game again.

### Fixed

- When the memory of the game is full, the mod leaves out what doesn't fit, and the game goes on. Before, it could crash.
- If the game or the PC stops while a setting is being saved, the file keeps its old content. That also counts for `modloader.ini`, which the Mods tab changes.
- The Stats tab could crash the game when another mod counts further than the game itself does.

### Known issues

- Of all gamepads only a DualSense was tested. If you have an Xbox gamepad or use GInput, please tell how it went: [#137](https://github.com/anc1eeent/parallax-hud-gta/issues/137).
- On SA-MP servers the pause menu has only the map, without the other tabs.
- Icons of More Radar Icons and similar mods don't show on the 3D map yet.
- With the mod Windowed Mode the resolution can't be changed in the settings: that mod sets the size of the window.
- The [known issues of 0.2.3](https://github.com/anc1eeent/parallax-hud-gta/releases/tag/v0.2.3) are still open.

Thanks to Abhi-nax and ninesixworm. They had tabs, a page for saving and support for GInput in their forks of this mod first: [Abhi-nax](https://github.com/Abhi-nax/parallax-hud-gta), [ninesixworm](https://github.com/ninesixworm/parallax-hud-gta). The code here was written separately.

## 0.2.3

The mod now works on SA-MP servers, two crashes are repaired, and the 3D map can be faster on slow video cards. Thanks to everyone who sent a report after 0.2.2.

### Installation

You need GTA San Andreas **1.0 US**. With any other version the mod stays off and says so in `ParallaxHUD.log`.

- **With [Mod Loader](https://github.com/thelink2012/modloader):** unpack the archive into the game folder.
- **With an ASI loader only:** copy the contents of `modloader/ParallaxHUD` from the archive into the game's `scripts` folder.

**To update,** unpack the archive over the old version. Your keys and settings are kept, and after 0.2.1 or 0.2.2 the 3D map is not made again.

### Added

- **SA-MP:** the pause menu, the settings and the 3D map work on servers. The menu has only Map, Settings and Quit Game there. The map shows the icons and the territories of the server, players and vehicles nearby, and has no fog. The game starts as SA-MP does it, without the start screen. ([#122](https://github.com/anc1eeent/parallax-hud-gta/issues/122))
- **Map Resolution** in Settings, Graphics: 540p, 720p, 900p or Same as Screen. With a lower one the video card has less work with the 3D map. The map gets softer, while names and icons stay sharp. The idea comes from [ninesixworm](https://github.com/ninesixworm/parallax-hud-gta) and their fork of this mod. Thank you!

### Fixed

- **Proper Shaders:** opening the 3D map in full screen with the Frame Limiter on ended in a black screen or a crash at `0x7F9A3C`. The map no longer restarts Direct3D. ([#117](https://github.com/anc1eeent/parallax-hud-gta/issues/117))
- **Nextgen Effects** and other mods that add effects to the map: loading a save could crash the game at `0x4AA3A1`. This is a fault of the game itself, and the mod now repairs it. ([#118](https://github.com/anc1eeent/parallax-hud-gta/issues/118))
- **Stats** in the pause menu opened Brief or the original map if one of them was open before. ([#119](https://github.com/anc1eeent/parallax-hud-gta/issues/119))

### Known issues

- Support for SA-MP is new and was tried with one version of its client. Some servers forbid mods, so read their rules first.
- With Proper Shaders in full screen, the picture can stay black after you switch to another window. The authors of Proper Shaders recommend the Windowed Mode mod.
- In one modpack the game closes before the start menu. The cause isn't known yet: [#120](https://github.com/anc1eeent/parallax-hud-gta/issues/120).
- The [known issues of 0.2.2](https://github.com/anc1eeent/parallax-hud-gta/releases/tag/v0.2.2) are still open.

## 0.2.2

Your mods in the settings, a start menu for those who like it plain, and a map that gets along with Proper Shaders.

### Installation

You need GTA San Andreas **1.0 US**. With any other version the mod stays off and says so in `ParallaxHUD.log`.

- **With [Mod Loader](https://github.com/thelink2012/modloader):** unpack the archive into the game folder.
- **With an ASI loader only:** copy the contents of `modloader/ParallaxHUD` from the archive into the game's `scripts` folder.

**To update,** unpack the archive over the old version. Your keys and settings are kept, and the 3D map is not made again.

### Added

- **Mods**, a new tab in the settings, if you use Mod Loader. It lists all your mods: **Enter** turns one on or off, **+** and **−** change its priority. Mods with plugins or scripts need a restart of the game, and the tab says which ones these are.
- **Start Menu** in Settings, Display: **Simple** shows a plain green background instead of the live view of San Andreas. The menu is there sooner and runs at more frames per second.

### Fixed

- The 3D map works together with Proper Shaders. Before, the buildings were missing. Thanks to the player who sent a log and a screenshot.
- Cities and counties always have their names on the map. San Fierro, Las Venturas and others had none if there were many icons around.

### Known issues

- Turning off many mods at once can crash the game, so turn off a few at a time.
- With the simple start menu there are no pictures on the Load Game screen: they are taken from the live view.
- The other [known issues of 0.2.0](https://github.com/anc1eeent/parallax-hud-gta/releases/tag/v0.2.0) are still open, except that the mods of Mod Loader now have their place in the settings.

## 0.2.1

The 3D map, repaired. Roads, walls, yards and the coast are now much closer to what one sees in the game.

### Installation

You need GTA San Andreas **1.0 US**. With any other version the mod stays off and says so in `ParallaxHUD.log`.

- **With [Mod Loader](https://github.com/thelink2012/modloader):** unpack the archive into the game folder.
- **With an ASI loader only:** copy the contents of `modloader/ParallaxHUD` from the archive into the game's `scripts` folder.

**To update,** unpack the archive over the old version. Your keys are kept. After an update from 0.2.0 the mod makes the map again by itself, once and in the background: it took 35 seconds on a laptop with eight threads. The new map needs 136 MB on the disk instead of 112.

### Added

- **Walls, fences, railings and posts**, seen from nearby. From above the map stays as calm as before.
- **Dirt roads, paths in parks** and about 70 streets that were missing, among them the winding street of San Fierro.
- **Tunnels** have dark openings, and roads lead up to them.

### Fixed

- Streets in parks, on golf courses and airports that the game doesn't have, and roads that led through houses.
- Roads that ended under bridges, and cracks at junctions on slopes.
- Missing roofs, and missing posts under canopies and cranes.
- Missing walls of canals and highways.
- Gaps between the coast and the quays.
- Wrong colors of yards, lawns and the banks of canals.

### Known issues

- Two players report that the 3D map doesn't work together with Proper Shaders. If you use both, please [open an issue](https://github.com/anc1eeent/parallax-hud-gta/issues/new/choose) and attach `ParallaxHUD.log` and `ProperShaders.log`.
- Small flaws are left on the map, such as sharp edges on some rocks.
- The [known issues of 0.2.0](https://github.com/anc1eeent/parallax-hud-gta/releases/tag/v0.2.0) are still open.

## 0.2.0

The map of San Andreas in 3D, in the style of GTA 6: flat from above, and tilting into streets and towers as you zoom in. The mod makes it on your PC, from your own copy of the game.

![Las Venturas on the 3D map](https://raw.githubusercontent.com/anc1eeent/parallax-hud-gta/v0.2.0/docs/images/map.jpg)

### Installation

You need GTA San Andreas **1.0 US**. With any other version the mod stays off and says so in `ParallaxHUD.log`.

- **With [Mod Loader](https://github.com/thelink2012/modloader):** unpack the archive into the game folder.
- **With an ASI loader only:** copy the contents of `modloader/ParallaxHUD` from the archive into the game's `scripts` folder.

**To update from 0.1.0,** unpack the archive over the old version. Your keys are kept.

### The first start

The mod makes the 3D map once, in the background. You can play meanwhile: a thin bar on the start screen and in the pause menu shows the progress, and the original map opens until the new one is ready. It took 34 seconds on a laptop with eight threads, and takes longer with fewer. The finished map needs 112 MB on the disk.

### Added

- **3D map** instead of the map page in the pause menu, with a 2D view as well. It works with the keyboard, the mouse and a gamepad.
- **Icons** for the places on the map, and an index that lists them by kind and flies to the one you choose.
- **Names** of cities and districts in the game's language, and a border around the district you point at.
- **A route** along the roads to your waypoint, with its length.
- **Gang territories**, each with its own frame. **G** hides them and shows them again.
- **Fog** over the places where you have never been. **Map Fog** in Settings, Display turns it off.
- **Ukrainian and Russian** for the menus, the map with its names, and the missions on the Load Game screen. Choose them with **Menu Language** in Settings, Language. In a game with the Russian translation of SanLtd Team the mod is in Russian by itself.

### Screenshots

![A route from Jefferson to a house in Mulholland](https://raw.githubusercontent.com/anc1eeent/parallax-hud-gta/v0.2.0/docs/images/map-route.jpg)

### Known issues

- Maps and buildings that other mods add through Mod Loader are not on the 3D map: it shows the original ones.
- With many large mods the game can have too little memory left to make the map. The original map stays then, and `ParallaxHUD.log` says so.
- The map hasn't been tested on a weak PC yet.
- The prompts show the keys of the keyboard, also when you play with a gamepad.
- The start screen, Load Game and the settings are used with the keyboard. The mouse and the gamepad work in the pause menu and on the map.
- While one of the mod's screens is open, the mouse can't leave the game window without Alt+Tab.
- Brief, Stats and the page for saving the game still look as in the original.
- Mod Loader's own menu can't be opened from the new menus yet.
- With some keyboard layouts, such as Ukrainian, two keys on the Controls tab can show the same sign.
- Mission summaries on the Load Game screen are only in English, Ukrainian and Russian.
- Ukrainian and Russian are for the mod. Subtitles, Brief and Stats stay in the language of the game.
- With other fan translations, names on the map can have wrong letters. `ParallaxHUD.log` says so then.

## 0.1.0

The first public release: the menus of GTA San Andreas in the style of GTA 6. The HUD, the minimap and the map page are still the game's own.

![The start screen](https://raw.githubusercontent.com/anc1eeent/parallax-hud-gta/v0.1.0/docs/images/start-screen.jpg)

### Installation

You need GTA San Andreas **1.0 US**. With any other version the mod stays off and says so in `ParallaxHUD.log`.

- **With [Mod Loader](https://github.com/thelink2012/modloader):** unpack the archive into the game folder.
- **With an ASI loader only:** copy the contents of `modloader/ParallaxHUD` from the archive into the game's `scripts` folder.

### Added

- **Start screen** over a live view of San Andreas. With a save, it shows the town where you saved, at the time and in the weather of the save.
- **Load Game** screen with the mission, progress, date, town and a picture for each save. Deleted saves go to the Recycle Bin.
- **Pause menu**: a side panel over a blurred frame of the game.
- **Settings** in six tabs: Controls, Mouse, Display, Graphics, Audio and Language.
- **Controls** tab with every key on a picture of a keyboard and a mouse. Keys are changed right there, and there are four schemes: Default, Modern, Left-Handed and Custom.
- The mod's texts in the game's five languages: English, French, German, Italian and Spanish.

### Screenshots

![The pause menu](https://raw.githubusercontent.com/anc1eeent/parallax-hud-gta/v0.1.0/docs/images/pause-menu.jpg)
![The Controls tab](https://raw.githubusercontent.com/anc1eeent/parallax-hud-gta/v0.1.0/docs/images/settings-controls.jpg)
![The Display tab](https://raw.githubusercontent.com/anc1eeent/parallax-hud-gta/v0.1.0/docs/images/settings-display.jpg)

### Known issues

- The start screen, Load Game and the settings are used with the keyboard. The mouse and the gamepad work in the pause menu.
- While one of the mod's screens is open, the mouse can't leave the game window without Alt+Tab.
- Map, Brief, Stats and the page for saving the game still look as in the original.
- Mod Loader's own menu can't be opened from the new menus yet.
- With some keyboard layouts, such as Ukrainian, two keys on the Controls tab can show the same sign.
- Mission summaries on the Load Game screen are in English only.
