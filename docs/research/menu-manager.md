# Research: the stock menus and the pause menu

**Question:** how can the mod replace the look of the pause menu while the game keeps running its own menu, and what does GTA 6's pause menu do that we want to bring over?

**Answer:** three functions are enough. `CMenuManager::DrawBackground` draws the whole open page, `CMenuManager::UserInput` handles all input on it, and `CMenuManager::CheckForMenuClosing` opens and closes the menu. The mod hooks these three, takes over the pages it has its own version of, and lets the game's code run for every other page. Which page is open stays the game's own state, so stock pages open from the new menu and return to it without extra work.

Addresses are for GTA SA 1.0 US. Names are given as in plugin-sdk, with the [gta-reversed](https://github.com/gta-reversed/gta-reversed) name where it says more. gta-reversed has no license and is used as a reference only; no code is copied from it.

---

## GTA 6's pause menu

From screenshots and guides published since the game's release:

- Six items on the main page: Map, Game, Store, Help, Photo Studio, Settings ([ViceManual][vicemanual], [GTA Playbook][playbook]).
- **Game** opens a second page in the same panel: the logo gives way to the heading "GAME", the items have no icons and are separated by thin lines, and the build number is at the bottom ([ViceManual][vicemanual-game]). It holds Save Game, Load Game and New Game; during a mission there are also Retry Checkpoint and Restart Mission ([Vice Legend][vicelegend]).
- **Map** has four tabs of its own: Jason & Lucia, Map, Brief and Progress ([Vice Legend][vicelegend]). Brief holds objectives and help texts; Progress holds statistics.
- The game stands still while the menu is open ([The Droid Guy][droidguy]).

Measured on a 1280×720 screenshot and converted to our 1920×1080 canvas:

| Element | Size and place |
|---|---|
| Panel | 544 wide, full height, almost opaque on the left, slightly transparent on the right |
| Items | from x = 32 to 512, 64 high, 72 apart, the first one at y = 216 |
| Selected item | white bar: solid for the left half, then fading to about a third, with a thin outline |
| Item text | about 27 units, regular weight, 88 from the left edge |
| Background | the last frame, strongly blurred, with red and blue fringes at the edges of shapes, darkened towards the corners |
| Prompts | bottom right, 58 from the right edge |

### What San Andreas gets

| GTA 6 | San Andreas | Why |
|---|---|---|
| Map | Map | our own 3D map since v0.2; the stock page when there is no scene to show |
| Game | Game: Load Game, New Game | San Andreas saves only at save points, so there is no Save Game; saves are deleted on the Load Game screen |
| — | Quit Game | a PC game needs it; on the main page, where it is easy to find |
| Store | — | nothing to sell |
| Help | Brief | the closest page San Andreas has: the latest mission instructions and messages |
| Photo Studio | — | no photo mode |
| Settings | Settings | the mod's own settings screen |
| Progress (a map tab) | Stats | on the main page until the map gets its tabs, otherwise nothing would open it |

## How the stock menu works

### Opening and closing

`CMenuManager::Process` (`0x57B440`) runs every frame from `CGame::Process`, in the game and in the menu. While the menu is open it calls `UserInput`; after that it always calls `CheckForMenuClosing` (`0x576B70`), which toggles the menu when one of these is true:

| Trigger | Notes |
|---|---|
| Esc was just pressed | not during a replay or a cutscene; in the menu, only on the pause page and the first save pages |
| `m_bStartUpFrontEndRequested` (`m_bActivateMenuNextFrame`) | set at startup, and by the window procedure whenever the game's window **gets the focus back** while a game is loaded and no menu is open |
| `m_bShutDownFrontEndRequested` (`m_bDontDrawFrontEnd`) | set by Resume, New Game, a finished load and so on |

`m_bSaveMenuActive` (`m_bIsSaveDone`) opens the save page at a save point.

Opening the menu shows two black frames (`DoRWStuffStartOfFrame` and `DoRWStuffEndOfFrame`, `0x53D840`), loads the menu's textures and starts `CTimer::StartUserPause`, which stops the game's time. Closing undoes all of it and saves the settings.

### Drawing

While `m_bMenuActive` is set, the main loop (`Idle`, `0x53E920`) skips the world and the HUD and calls only `CMenuManager::DrawFrontEnd` (`0x57C290`). That prepares the render states and ends in `DrawBackground` (`0x57B750`), which in spite of its name draws everything: background, page contents, items, messages and the mouse cursor.

So **no frame of the game is drawn while the menu is open**, and the picture behind our menu has to be taken before the menu opens.

### Pages and items

The open page is `m_nCurrentMenuPage` and the selected item `m_nCurrentMenuEntry`. Pages are described in a table (`aScreens`): title, parent page, the parent's item to select on the way back, and up to 12 items with an action and a target page. `SwitchToNewScreen` (`0x573680`) moves to a page; with −2 it goes back to the parent.

| Page | Number | Parent, its item |
|---|---|---|
| Pause menu | 41 | — |
| "No page yet" (`SCREEN_INITIAL`) | 42 | drawing the menu turns it into 41, or into 34 in the start menu |
| New / Load / Delete Game | 1 | 42, item 1 |
| Map | 5 | 42, item 2 |
| Stats | 0 | 42, item 3 |
| Brief | 2 | 42, item 4 |
| Options | 33 | 42, item 5 |
| Load Game slots | 9 | 1, item 1 |
| Delete Game slots | 10 | 1, item 2 |

The start menu and the pause menu are the same code and share pages. `m_bGameNotLoaded` (`m_bMainMenuSwitch`) tells them apart.

### Input

`UserInput` (`0x57FD70`) reads the keyboard, the mouse and the gamepad and calls `ProcessMenuOptions` with the result. The game compares the state of each key with the previous frame, and refreshes that state once per frame, at the start of `CGame::Process`.

## Approach

**Chosen:** hook `CheckForMenuClosing`, `UserInput` and `DrawBackground`.

- Pages 41 and 42 are our main page, page 1 is our Game page. The settings and the map cover our main page, so the game's own state doesn't change while they are open. Input and drawing for them are the mod's; for all other pages the original functions run.
- Leaving a stock page sets page 42 or 1, and our menu is back, with the item it was opened from selected (`m_nCurrentMenuEntry`).
- The mod's keyboard state is read at the start of the frame, before the game reads its own. One key press is then seen in the same frame by both, and never acts twice when a page changes hands.

**Rejected: our own menu with the stock one switched off.** The mod would have to pause time and sound, release the mouse and restore all of it itself, and every stock page would still need the stock menu.

**Rejected: changing the `aScreens` table and restyling the stock drawing.** Texts, positions and items could be changed, but not the panel, the bar, the icons or the fonts.

### The picture behind the menu

1. The game wants to open the menu. The mod holds that back and asks for a picture.
2. The game draws one more frame. After the world and its post effects, and before the HUD, the mod copies the frame: scaled down on the graphics card in steps of one half to 270 lines, then read into memory (`GetRenderTargetData`).
3. The small picture is blurred on the processor: three box blurs, which together are very close to a Gaussian blur. The time doesn't depend on the strength.
4. On the next frame the menu opens. The two black frames are not shown, so the last frame of the game stays on the screen until the menu is drawn.

The picture is an ordinary texture with a copy in memory, so Alt+Tab and resolution changes don't lose it. While the screen is faded to black the game draws no world; the menu then opens after three frames without a picture.

**Rejected: blurring on the graphics card every frame.** It needs render targets, which are lost on Alt+Tab, for a picture that never changes.

### No pause menu over the start screen

The start screen runs in a real, loaded game, so all triggers above would open the pause menu there. Before this change the mod blocked only Esc, and only once the panorama was on. Two ways were left: switching to another window and back, and pressing Esc while the panorama's world was still loading. Now every request is dropped from the moment the panorama's world is requested until the player's own game starts.

## To check in the game

The code is written from the sources above. These points need the real game:

- The frame is taken correctly with anti-aliasing on, and in full screen and windowed mode.
- Alt+Tab with the menu open, and a resolution change from its settings.
- The car radio after the Audio tab was open in the pause menu.
- Mods that change the same functions or how a frame is finished.

[vicemanual]: https://vicemanual.com/gta-6-screenshots
[vicemanual-game]: https://vicemanual.com/m/gta-6-game-menu-save.webp
[playbook]: https://gtaplaybook.com/gta6/guides/starting-missions/
[vicelegend]: https://vicelegend.com/en/entry/pause-menu-progress
[droidguy]: https://thedroidguy.com/gta-6-how-to-pause-1298247
