# Research: live world panorama behind the start menu

**Question:** can the start menu show a live view of the game world, with a camera that moves to a different view for each menu item, instead of a static background?

**Answer:** yes. The game can load the most recent save at startup, and the start menu then runs as our own screen on top of the live world. This changes how the start menu is built: it is not a restyled copy of the game's frontend menu.

Addresses are for GTA SA 1.0 US. Function names follow plugin-sdk and [gta-reversed](https://github.com/gta-reversed/gta-reversed), a community reconstruction of the game's code. gta-reversed has no license, so it is used as a reference for how the game works; no code is copied from it.

---

## How the game starts

The startup sequence is a state machine in `WinMain` (gta-reversed: `source/app/platform/win/WinMain.cpp`, `eGameState`):

| State | What happens |
|---|---|
| `INITIAL` → `TITLE` | Splash screens and intro videos |
| `FRONTEND_LOADING` → `FRONTEND_LOADED` | Core data is loaded; the world is **not** loaded yet |
| `FRONTEND_IDLE` | The stock start menu runs, with no world behind it |
| `LOADING_STARTED` | `InitialiseGame()` loads the world: after New Game, or after Load Game with a save slot |
| `IDLE` | The game is running |

So when the stock start menu is on screen, there is no world to show. A panorama needs the world loaded first.

## Loading the world without the menu

The menu starts a game by setting a few fields of `CMenuManager`; the main loop then loads the world. gta-reversed's fast loader uses this to load a save at startup without the player touching the menu (`CMenuManager::SimulateGameLoad`, `source/extensions/Configs/FastLoader.hpp`): it selects the slot and sets the "loading a save" flags, then lets the game's own loading path run.

The same works in the original executable. Existing ASI mods for SA 1.0 US already load a save directly at startup, for example *Remember Me* (gtagarage) and *!0fastload* (libertycity), and *SaveAnywhereSA* loads save slots from gameplay without the stock menu.

Save files are `GTASAsf1.b` … `GTASAsf8.b` in the user files folder (`Documents\GTA San Andreas User Files` by default). The most recent save is the file with the newest modification time.

## Loading behind the title screen

At startup the player sees three phases:

1. The intro videos (`Logo.mpg`, `GTAtitles.mpg`), which can be skipped.
2. The title screen with the copyright notice, while core data loads (`FRONTEND_LOADING`). Its image is `title_pc_US` from `models\txd\loadscs.txd`, faded in and out by `CLoadingScreen::DoPCTitleFadeIn` (`0x590860`) and `DoPCTitleFadeOut`.
3. The start menu.

Loading a save normally shows the loading screens instead: `CLoadingScreen` counts the load in 140 chunks and, about every 5 seconds, switches to the next `loadsc` artwork with a loading bar (`CLoadingScreen::NewChunkLoaded`, `0x590D00`; `DoPCScreenChange`, `0x590AC0`).

With the panorama, the title screen stays on until the world is ready: the loading screen keeps showing the title image instead of switching, and fades into the panorama when the save has loaded. The player sees the intro videos, then the title screen, then the start screen over the panorama. The extra loading time is spent on a screen the player already expects at startup, and the stock start menu is never drawn in between.

The stock loading bar is not shown on the title screen. Whether the start-up needs its own loading indicator is part of the menu design.

## Why the stock frontend can't host the panorama

Opening the menu pauses the game timer (`CTimer::StartUserPause`, gta-reversed: `source/game_sa/MenuManager.cpp`), and while `CMenuManager::m_bMenuActive` is set the in-game loop skips rendering the world and draws only the menu (`source/app/app_game.cpp`, `Idle()`). The pause menu works this way, which is why it shows a frozen screen.

For a live panorama the world has to keep running and rendering, so the start screen must be **our own screen drawn on top of the running game**, with the stock menu inactive. The stock menu is still used for sub-pages such as Options and Load Game, where pausing the world is fine.

## Keeping the story from running

After a save is loaded, the game runs normally: the player stands where they saved, and the mission scripts run. During the panorama this has to be held back:

- **Scripts:** `CTheScripts::Process` (`0x46A000`) is called once per frame from `CGame::Process`. Skipping it while the panorama is active pauses every script, including phone calls, gang attacks and mission triggers.
- **Player:** hidden and frozen, with player controls disabled, so nothing reacts to the player and input goes only to our menu.
- **HUD and radar:** hidden.
- **Time of day:** the clock keeps running. Restore the saved time when the player picks Continue, or freeze the clock.

New Game is not a problem: the world is never started as a new game. It is the save the player already has.

## Camera

`CCamera` supports a script-controlled camera with smooth moves; the game's scripted scenes use it. All of these are exposed by plugin-sdk:

| Function | Address | Use |
|---|---|---|
| `TakeControlNoEntity` | `0x50C8B0` | Take the camera away from the player |
| `SetCamPositionForFixedMode` | `0x50BEC0` | Put the camera at a point |
| `VectorMoveLinear` | `0x50D160` | Move the camera position from A to B over a duration, optionally eased |
| `VectorTrackLinear` | `0x50D1D0` | Turn the camera to look from point A to point B over a duration |
| `Restore` | `0x50B930` | Give the camera back to the player |

A flight between two viewpoints is `VectorMoveLinear` and `VectorTrackLinear` started together. Each menu item gets a viewpoint: a position and a look-at point.

Streaming follows both the camera and the player (`CStreaming::Update`, gta-reversed: `source/game_sa/Streaming.cpp`):

- Models are requested around the **camera**. When the camera is more than 50 m above the ground, only the low-detail LOD models are requested, which suits high panoramic views.
- Collision, object placements (IPL), pedestrians and vehicles are loaded around the **player**.

So a view far from where the player saved can show missing objects and an empty street. Move the hidden player near the current view, or load the area up front with `CStreaming::LoadScene` (`0x40EB70`).

## Menu items from the panorama

| Item | What happens | Loading screen |
|---|---|---|
| Continue | Restore the time, show the player and HUD, resume scripts, give the camera back | No: the world is already loaded |
| Load Game | Open the stock load page; loading a slot uses the same path as loading from the pause menu (`CGame::ShutDownForRestart`, `CGame::InitialiseWhenRestarting`) | Yes |
| New Game | The same restart path as New Game from the pause menu | Yes |
| Options | The stock options page over a paused world | No |
| Quit | The stock quit confirmation | No |

Load Game and New Game use paths the game already uses mid-game.

## Without a save

On the first launch there is no save to load. The start screen then uses a static background instead of the panorama: the stock menu artwork from the player's own game files. The same screen layout works for both cases.

## Risks and open questions

These need a prototype in the game:

- **Startup time:** the save loads before the start screen appears, so the title screen stays on longer than in the stock game. Measure it.
- **Holding the world:** check that skipping script processing and freezing the player keeps the world stable for minutes, with nothing reacting to the hidden player (police, gangs, traffic accidents).
- **Streaming:** how far the camera can look from the player's position before objects and LODs pop in.
- **Continue:** after Continue, the game should be in exactly the saved state apart from moving traffic and pedestrians.
- **Audio:** what plays during the panorama: ambient sound, radio, menu music.
- **Other mods:** fast loaders and "skip menu" mods also change the startup path and may conflict. Check the most common ones.

## Decision

The live panorama is feasible with the original executable, without our own 3D scene.

It ships in **v0.1**. The start screen is built as our own screen over the running game from the start, with the static background as the fallback when there is no save. The pause menu is unaffected: it remains a restyled stock menu over a paused game.
