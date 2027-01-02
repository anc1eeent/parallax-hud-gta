# Research: the last stock pages of the menu

**Question:** what does the mod need to draw Brief, Stats and Save Game itself, and how can every screen work with a gamepad?

**Answer:** the game gives away all of it. One function puts any line of its statistics into words. Another one gets every text that belongs into Brief, and a hook on it lets the mod keep a longer list of its own. Saving is a single call. For gamepads the mod reads XInput itself and takes the game's own state for all others.

Addresses are for GTA SA 1.0 US. gta-reversed has no license and is used as a reference only; no code is copied from it. How the menu as a whole works is in [menu-manager.md](menu-manager.md).

---

## Stats

`CStats::ConstructStatLine(line, page)` at `0x55A780` fills two buffers with one line of a page:

| Address | What is there |
|---|---|
| `0xC1B100` | the label, in the game's own letters |
| `0xC1AED8` | the value: "446.67ft", "$481.00", " 12 out of 50" |
| `0xB794CC` | the number of the statistic if the stock page draws it as a bar, or 0; a full bar is 1000 |
| `0xB71670` | the key of the text that was taken last: `STAT160` for the label of statistic 160 |

With a line that doesn't exist (the game itself passes 99999) it returns how many lines the page has now. Pages are numbered from 0: Player, Money, Weapons, Crimes, Gangs, Achievements, Missions, Misc. Together they have 232 lines. About half of them stay hidden while their value is 0, so the number of a line changes during the game, and the key is what tells which one it is.

Some lines come in two parts, the second one without a label. The levels of the weapon skills have keys of another kind, `STWE001` to `STWE010`; their values are the statistics 69 to 78.

## Brief

`CMessages::AddToPreviousBriefArray` at `0x69DD50` gets every text for Brief, together with the numbers and the name that belong into it. The game keeps 20 of them and forgets them whenever it loads the texts of another mission (`0x69EDC0`). So the mod hooks the function and copies the text at once.

What kind of text it is:

- **Help** comes from `CHud::SetHelpMessage`. The call returns to `0x588D0B`, and nothing else tells it apart.
- **Dialogue** begins with `~z~`: the game shows these lines only with subtitles on.
- Everything else is an **objective**.

Nobody's name is in the texts of dialogues, so the list can't say who is speaking.

Marks in the texts: `~r~`, `~g~`, `~b~`, `~y~`, `~p~` and `~w~` or `~s~` change the color, `~n~` starts a new line, `~k~~PED_SPRINT~` stands for the key of an action. The names of the actions are in `CControllerConfigManager::m_aszEventNames`.

## CJ

The tab draws a second CJ, made the way the game makes a pedestrian (`CPed::SetModelIndex`):

1. The model info of the player's model holds the body and the clothes that `CClothes::ConstructPedModel` has put together. `CreateInstance` (`0x4C5140`) copies it. The same works for the model of another character if a mod has changed the player's.
2. `RpAnimBlendClumpInit` (`0x4D6720`) prepares the copy for animations, and `CAnimManager::AddAnimation` (`0x4D3AA0`) gives it number 3 of its group: standing. `CClothes::GetDefaultPlayerMotionGroup` (`0x5A81B0`) knows the group for a fat or a strong CJ.
3. In every frame `RpAnimBlendClumpUpdateAnimations` (`0x4D34F0`) and `RpHAnimHierarchyUpdateMatrices` move the skeleton.
4. CJ's body has two bones that no animation moves, `301` and `302`. They hold his shoulders between the chest and the arms. `CPed::PreRenderAfterTest` puts them there with `CPed::ShoulderBoneRotation` (`0x5DF560`) after the skeleton has moved. Without it the shoulders sit wrong and look crumpled. Other characters don't have these bones.
5. The camera of the game stays where it is, and the model is put in front of it, turned upright to the screen. The size of the view window (`RwCamera::viewWindow`) tells how far away. The window can have another shape than the screen, so the bones, whose matrices are in the world, move apart or together by the difference. This comes last, because the function for the shoulders only understands bones of the right shape.
6. The light is one of its own: `SetAmbientColours` and `AddAnExtraDirectionalLight` (`0x735840`). The game sets its own lights again in every frame.
7. When the tab closes, the copy is destroyed as in `CEntity::DeleteRwObject`.

The names of the weapons aren't in the texts of the game, so the mod has its own (`WeaponNames.cpp`).

## Save Game

At a save point the script sets `CMenuManager::m_bSaveMenuActive`, and `CheckForMenuClosing` opens the menu on page 16, or on page 22 with a warning if cheats were used (`CCheat::m_bHasPlayerCheated`). The script goes on when the menu has closed, whether the player has saved or not.

`C_PcSave::SaveSlot` at `0x619060` writes the file. It returns 0 for success, although plugin-sdk calls the result a bool. `C_PcSave::PopulateSlotInfo` brings the game's own list of saves up to date afterwards.

## Gamepads

What the game does with them:

- It reads the first joystick of DirectInput (`CPad::ProcessPad`, `0x746A10`) and numbers its buttons in an order that fits neither Xbox nor PlayStation gamepads of today.
- While no menu is open, `CPad::NewState` also has what the keyboard means: Space is Cross. In a menu it has only the gamepad.
- Start does nothing. GInput adds that, vibration and the controls of the PlayStation 2.
- GInput replaces the check for Esc in `CMenuManager::CheckForMenuClosing` (`0x576B9F`). Its own opens the menu with Esc or Start, but only if neither was down in the frame before. So the mod, which opens the menu a few frames after the press, hides Start from it for that moment.

What the mod does with them:

1. A gamepad that XInput knows is read right from Windows. Steam Input and DS4Windows show every gamepad as one of these.
2. A joystick made by Sony (vendor `0x054C` at `0xC9214C`) is read from `ControlsManager.m_currPadState`: DualShock 4 and DualSense number their buttons in the same way.
3. For all others, `CPad::NewState` has to do. That is also where GInput writes.

Asking XInput for a gamepad that isn't connected takes a noticeable time, so the mod asks for one of the four places every second and a half.
