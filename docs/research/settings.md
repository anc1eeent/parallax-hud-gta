# Research: game settings

**Question:** how does every option on the stock settings pages work, so the mod's own settings screen can change them exactly as the game does?

**Answer:** every option is a field of `CMenuManager` (a few live in `CCamera`, `CVehicle` and `Fx_c`). The stock menu changes the field, calls one apply function, and saves all settings at once with `CMenuManager::SaveSettings`. The mod does the same three steps, so its settings stay compatible with the stock menu, the settings file and other mods.

Addresses are for GTA SA 1.0 US. Field names are given as gta-reversed / plugin-sdk where they differ; gta-reversed has no license and is used as a reference only.

---

## Stock pages

| Page | Options |
|---|---|
| Controller Setup | Configuration (mouse + keys / joypad), Redefine Controls (on foot, in vehicle), Mouse or Joypad settings, Restore Defaults |
| Mouse Settings | Mouse Sensitivity, Invert Mouse Vertically, Steer With Mouse, Fly With Mouse |
| Joypad Settings | Invert left stick X / Y, swap left axes, invert right stick X / Y, swap right axes |
| Audio Setup | Radio Volume, SFX Volume, Radio EQ, Radio Auto-Tune, Radio Station, User Track Options, Restore Defaults |
| User Track Options | Play Mode, Automatic Media Scan, Scan User Tracks |
| Display Setup | Brightness, Map Legend, Radar Mode, HUD, Subtitles, Store Gallery Photos, Advanced, Restore Defaults |
| Advanced Display | Draw Distance, Frame Limiter, Widescreen, Visual FX Quality, Mip Mapping, Anti-Aliasing, Resolution |
| Language | English, French, German, Italian, Spanish (depending on the executable) |

Page layout lives in `aScreens` (gta-reversed: `Frontend/FrontendScreensPC.h`), option handling in `CMenuManager::ProcessMenuOptions` (`0x576FE0`), `ProcessPCMenuOptions` (`0x57CD50`) and `CheckSliderMovement` (`0x573440`).

## Options

### Sliders

The stock sliders move in 16 steps. Each step applies the value at once and saves the settings.

| Option | Field | Range, step | Apply | Default |
|---|---|---|---|---|
| Brightness | `m_PrefsBrightness` / `m_nPrefsBrightness` (int) | 0–384, step 363/15 | `CMenuManager::SetBrightness(value, false)` | 256 |
| Draw Distance | `m_fDrawDistance` / `m_fPrefsLOD` (float) | 0.925–1.8, step 7/128 | `CRenderer::ms_lodDistScale = value` | 1.2 |
| Radio Volume | `m_nRadioVolume` / `m_nPrefsMusicVolume` (int8) | 0–64, step 4 | `AudioEngine.SetMusicMasterVolume(value)` | 64 |
| SFX Volume | `m_nSfxVolume` / `m_nPrefsSfxVolume` (int8) | 0–64, step 4 | `AudioEngine.SetEffectsMasterVolume(value)` | 64 |
| Mouse Sensitivity | `CCamera::m_fMouseAccelHorzntl` (float) | 1/3200–1/200, step 1/3000 | the field itself | 0.0025 |

Brightness in the stock game is the monitor's gamma (`CGamma::SetGamma`, `0x747200`). It has no effect in a window, and modern Windows can ignore it in full screen too: on a test PC the stock slider did nothing. The mod therefore keeps the gamma at the default setting's value and scales the colors of every finished frame instead, just before `RsCameraShowRaster` (`0x619440`) shows it: from ×0.5 at 0 to ×1.5 at 384, unchanged at 256. The value stays in the same field, so the stock slider works as well.

Mouse sensitivity changes only the horizontal value in the stock game; the vertical one (`m_fMouseAccelVertical`) stays as it is, a known bug.

### On / off

| Option | Field | Apply | Default |
|---|---|---|---|
| Radio EQ | `m_bRadioEq` / `m_bPrefsRadioEq` | `AudioEngine.SetBassEnhanceOnOff` | on |
| Radio Auto-Tune | `m_bRadioAutoSelect` / `m_bPrefsRadioAutoSelect` | `AudioEngine.SetRadioAutoRetuneOnOff` | on |
| Automatic Media Scan | `m_bTracksAutoScan` / `m_bPrefsTracksAutoScan` | — | off |
| Map Legend | `m_bMapLegend` / `m_bPrefsShowLegends` | — (read by the map page) | off |
| HUD | `m_bHudOn` / `m_bPrefsShowHud` | — | on |
| Subtitles | `m_bShowSubtitles` / `m_bPrefsShowSubtitles` | — | off |
| Store Gallery Photos | `m_bSavePhotos` / `m_bPrefsSavePhotos` | — | on |
| Frame Limiter | `m_bPrefsFrameLimiter` / `m_bPrefsVsync` | — | on |
| Widescreen | `m_bWidescreenOn` / `m_bPrefsUseWideScreen` | — | off |
| Mip Mapping | `m_bPrefsMipMapping` | `RwTextureSetMipmapping` | on |
| Invert Mouse Vertically | `CMenuManager::bInvertMouseY` (static) | — | off |
| Steer With Mouse | `CVehicle::m_bEnableMouseSteering` | — (mouse + keys only) | off |
| Fly With Mouse | `CVehicle::m_bEnableMouseFlying` | — (mouse + keys only) | on |
| Joypad: invert X1, Y1, X2, Y2 | `m_bInvertPadX1` … `m_bInvertPadY2` | — | off |
| Joypad: swap axes 1, 2 | `m_bSwapPadAxis1`, `m_bSwapPadAxis2` | — | off |

**Mip Mapping** can only be changed in the frontend before a game is loaded (`m_bMainMenuSwitch`): textures that are already loaded keep their mip maps. On our start screen a game is running, so this option has to say that it applies after a restart.

### Lists

| Option | Field | Values | Apply | Default |
|---|---|---|---|---|
| Radar Mode | `m_nRadarMode` / `m_nPrefsRadarMode` | Map & blips, Blips only, Off | — | Map & blips |
| Visual FX Quality | `g_fx.m_FxQuality` | Low, Medium, High, Very High | `g_fx.SetFxQuality` | High |
| Configuration | `m_ControlMethod` / `m_nController` | Mouse + keys, Joypad | also sets `CCamera::m_bUseMouse3rdPerson` | Mouse + keys |
| Radio Station | `m_nRadioStation` / `m_nPrefsRadioStation` | the radio stations | `CMenuManager::ScrollRadioStations(direction)` (`0x573A00`), which retunes | — |
| Play Mode | `m_RadioMode` / `m_nPrefsRadioMode` | Radio, Random, Sequential | — | Radio |
| Language | `m_nPrefsLanguage` | the languages of the executable | `InitialiseChangedLanguageSettings(false)` (`0x573260`) | — |

**Radio Station** plays while the stock Audio page is open: the page calls `AudioEngine.StartRadio` when it opens and `StopRadio` when it closes. In the game every vehicle has its own station, so the choice is only heard in the menu, unless the player opens the menu while driving. `DoSettingsBeforeStartingAGame` (`0x573330`), which runs before every new or loaded game, replaces it with a random station; the mod keeps the player's choice.

The game turns the radio off when nobody is in a vehicle and the game isn't paused (`CAERadioTrackManager::CheckForPause`, `0x4EA590`). Behind our screen the world keeps running, so the mod hooks that function while its Audio tab is open.

**Radio Auto-Tune** doesn't pick a station for the vehicle: when the player gets into another vehicle within a minute, it starts the station the last one was playing.

**Automatic Media Scan** looks for user tracks when the audio system starts, so it works from the next start of the game.

### Options that need confirmation

| Option | How the stock menu does it |
|---|---|
| Resolution | ←/→ only change the shown mode (`m_nDisplayVideoMode`, from the game's video mode list, `GetVideoModeList`, `0x745AF0`). Enter applies: `m_nPrefsVideoMode = shown`, `SetVideoMode` (`0x745C70`), center the mouse, `CPostEffects::DoScreenModeDependentInitializations`. |
| Anti-Aliasing | ←/→ change the shown level (`m_nDisplayAntialiasing`, 1 to min(4, the device's maximum)). Enter applies: `RwD3D9ChangeMultiSamplingLevels`, then `SetVideoMode` with the current mode. |

Both reset the Direct3D device. The stock menu does this with a game loaded too, so the world behind our screen is not a special case. The glyph atlases are made for one screen size, so the mod drops them after the reset.

`GetVideoModeList` returns one string per RenderWare video mode, or `nullptr` for a mode the game doesn't offer: not full screen, smaller than 640×480, an unusual aspect ratio, or too large for the video memory the game thinks is free. At startup the game accepts a saved mode only if it is in this list, so the mod offers the same modes and no others, each size once.

Leaving the row without pressing Enter puts the value in use back, in the stock menu and in ours. The stock menu shows anti-aliasing levels as Off, 1, 2, 3: the field's value minus one. Restore Defaults turns anti-aliasing off and leaves the resolution alone.

### Actions

| Action | How |
|---|---|
| Scan User Tracks | sets `m_bScanningUserTracks`; the menu shows progress |
| Redefine Controls | the stock key binding page (`SCREEN_CONTROLS_DEFINITION`, on foot and in vehicle): a key-capture UI with its own input handling; see [Key bindings](#key-bindings) |
| Restore Defaults (per page) | `SetDefaultPreferences(page)` (`0x573AE0`), then for Advanced Display `RwD3D9ChangeMultiSamplingLevels` + `SetVideoMode`, for Controller Setup `ControlsManager.ReinitControls`, then `SaveSettings` |

## Key bindings

`ControlsManager` (`0xB70198`) holds a table of 59 actions. Each action has four places: two keyboard keys, a mouse button and a gamepad button, and each place has a code and a number that says in which order the places were set.

- An empty keyboard place holds `rsNULL` (1056); an empty mouse or gamepad place holds 0.
- Letters, digits and signs have their character as the code, translated with the player's keyboard layout. The other keys have codes from 1001 up (`RsKeyCodes`).
- The game reads one set of actions on foot, another one through a scope and another one in a vehicle. Two actions may therefore share a key when no set has both, such as Next Weapon and Scope: Zoom Out on the mouse wheel.
- The stock page refuses F1 to F3 (replays) and the Windows keys.
- `CMenuManager::SaveSettings` writes the whole table into `gta_sa.set`.

The default keys follow the language: French has Z, Q and A where English has W, A and Q, and German swaps Y and Z. The stock page's own reset is `ControlsManager.ReinitControls`; the mod writes the same keys itself, so the gamepad buttons stay as they are.

### The Controls tab

The layout follows the Control Scheme tab of GTA 6, with a keyboard and a mouse in place of the gamepad.

![The Controls tab](../design/controls.png)

| GTA 6 | Here |
|---|---|
| Control Scheme: Default, Classic, Left-Handed | Default (the game's own keys), Modern (sprint on Shift, jump on Space, crouch on Ctrl, action on E), Left-Handed (for the mouse in the left hand), and Custom once the player has changed a key |
| Previews: On Foot, Aiming, Melee, Land / Water Vehicles, Aircraft, Bicycle, Swimming, Parachute | The same ones, plus Special Vehicles (hydraulics, turrets, moving arms) |
| Controller tab | Only a Gamepad on / off option for now. San Andreas can also invert and swap the axes of the sticks (see [On / off](#on--off)); it has no settings for vibration strength or dead zones |

Unlike in GTA 6, the keys are changed right in the preview: Enter goes from the list to the keys, Enter on a key waits for the new one, and Del clears it.

- A new key is taken away from every action that is active at the same time, and the tab says from which. The stock page does the same, but silently.
- A situation with an action that has no key gets a red mark in the list.
- The player's own keys are also kept in `ParallaxHUD/own-keys.json`, so trying another scheme doesn't lose them. The game itself never reads this file.
- Every key is white, like the key caps of the prompts. The color of a group shows on the side of its keys, and fills a key only while it is selected. The colors come from San Andreas' artwork: green, gold and pink, with a blue for the radio.

## Saving and loading

- `CMenuManager::SaveSettings` (`0x57C660`) rewrites the whole `gta_sa.set` in the user files folder: version, key bindings (`ControlsManager.SaveSettings`), then every option above in a fixed order, with three marker bytes to detect a damaged file.
- `CMenuManager::LoadSettings` (`0x57C8F0`) reads it at startup and applies everything; a damaged or old file falls back to the defaults.
- The stock menu saves after every change, slider steps included.

Because the mod changes the same fields and calls `SaveSettings`, the file format stays the game's own, and removing the mod leaves the settings as they were set.

The game has no option for the fog on the map, so **Map Fog** is the mod's own. It is kept in `ParallaxHUD/settings.json`; without this file the fog is on.

## Approach

**Chosen:** the settings screen keeps its own list of options. Each option knows its field, range, labels, apply function and default from the tables above. On a change the mod writes the field, calls the apply function and `SaveSettings`, exactly as the stock menu does.

**Rejected:** driving the stock menu behind the scenes (setting `m_nCurrentScreen` and the selected item, then calling `ProcessMenuOptions`). It would need the stock menu active, which pauses the world and hides the panorama, and depends on the stock page layouts.

**Key bindings** are changed on our own screen too, in the Controls tab. The mod writes the same table as the stock page.

## Open questions

- Resolution and anti-aliasing changes from our screen, with the panorama running.
- Which language values the 1.0 US executable accepts.
