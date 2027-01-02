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

## The start menu without the panorama

A player can choose a plain background instead, with **Start Menu** in Settings, Game. Then everything above is left out: no world is loaded, and the game waits in `FRONTEND_IDLE` as it does without the mod. The start screen takes the place of the stock menu there, through the same hooks that replace the pause menu: `CMenuManager::DrawBackground` (`0x57B750`) draws it and `CMenuManager::UserInput` (`0x57FD70`) passes it the keys.

- The menu is there as soon as the title screen has faded out. The 200 frames in which the game only holds the title picture are left out too.
- Nothing but a few rectangles is drawn, so the frame rate is as high as the PC and its screen allow. The game's own frame limiter isn't used in this state.
- **Continue** and **New Game** set the same flags as the stock pages. There is no running game to restart, so for a save it is enough to choose the slot and to leave the menu.
- From there the game loads its world for the first time and would show the `loadsc` artwork with the loading tune. After the panorama this never happens, because the loading screen has ended by then. So the start screen ends it itself, with `CLoadingScreen::Shutdown` (`0x58FF10`), as soon as it has faded to black. `NewChunkLoaded` then does nothing, and the mod's own loading screen is there instead (see below).
- The pictures on the Load Game screen are taken from the panorama, so they are missing.
- The 3D map isn't made in this menu. It begins with the first frame of the game, when it is known how much memory the world leaves.

The option can be changed in the start menu itself, and the change shows as soon as the settings close:

- **To the plain background:** it covers the panorama. The world stays loaded until the next start, so the frame rate stays that of the panorama.
- **To the panorama:** the start screen fades to black, and the game leaves its menu and loads the world in the same way as at startup. The start screen comes back in front of it.

## Keeping the story from running

After a save is loaded, the game runs normally: the player stands where they saved, and the mission scripts run. During the panorama this has to be held back:

- **Scripts:** `CTheScripts::Process` (`0x46A000`) is called once per frame from `CGame::Process`. Skipping it while the panorama is active pauses every script, including phone calls, gang attacks and mission triggers.
- **Scripts of CLEO:** the main script gets one step, which creates the player. Those of CLEO don't: they would load models and register with CLEO+ in a world that ends soon, and begin anew in the next one. What was left of the first time crashed the game later ([#140](https://github.com/anc1eeent/parallax-hud-gta/issues/140)). They are taken out of the list of scripts for that step and put back afterwards, so CLEO can remove them as usual.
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

That path has a fault of its own, which mods for effects bring out: a crash at `0x4AA3A1` while the save loads. `Fx_c::Reset` (`0x49EAE0`) deletes all effects, but the list of effects that belong to objects still points to them. Objects that can be seen from more than 300 meters keep their models over the restart. If a save is being loaded, `CStreaming::RemoveBigBuildings` (`0x4093B0`) then removes these models, and `Fx_c::DestroyEntityFx` (`0x4A1280`) stops effects that are already deleted. The waves of Nextgen Effects are seen from 2000 meters. The mod empties the list first, with the game's own `Fx_c::ExitEntitySystems` (`0x4A12D0`): see `EffectsFix.cpp`.

## The loading screen

A restart into a save or a new game happens outside of the main loop (`0x748DDA`): `CGame::ShutDownForRestart` (`0x53C550`), then `CGame::InitialiseWhenRestarting` (`0x53C680`). The game draws nothing for all that time. It begins a frame with the text "Loading Data", but never shows it, because `CMenuManager::MessageScreen` (`0x579330`) doesn't end the frame that it begins. So the screen stays as the menu has left it. Afterwards the game holds the world behind black for another 1.75 seconds and fades it in for 3 seconds (`DoFade`, `0x53E600`).

The mod covers all of it with one screen of its own (`Loading.cpp`):

1. The menu puts it up. Over the panorama its picture is the last frame of the panorama, which shows the town of the save anyway. In the pause menu it is the picture of the save if there is one, or else the background of the menu.
2. While the game loads, the mod draws a frame now and then from `CStreaming::ProcessLoadingChannel` (`0x40E170`), which is called for every piece that has come from the disk. Showing a frame waits for the screen, so after each one the mod waits nine times as long as it took: the loading gets at most a tenth slower.
3. The line at the bottom follows the number of models that are still to come. For the first world of a session it follows the 140 steps of `CLoadingScreen::NewChunkLoaded` (`0x590D00`).
4. When the game fades the world in, the picture fades out with it.

If a save can't be used, the game says so in frames that it doesn't show either, and starts a new game. The loading screen shows a message of its own then.

After a death or an arrest nothing is loaded: the game only fades to black and moves CJ. So there is no loading screen.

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
