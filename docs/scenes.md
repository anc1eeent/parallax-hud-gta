# Panorama scenes

The start screen shows a live view of San Andreas: a **scene**. Each scene is a place, the camera shots for each page of the start screen, and the times of day and weather it suits. Scenes live in [`assets/scenes.json`](../assets/scenes.json); adding one needs no code and no rebuild.

## How a scene is chosen

- **With a save:** a scene in the town where the player saved (Los Santos, San Fierro, Las Venturas or the countryside), preferring scenes whose hours include the save's time. The scene is shown at the save's time and weather, so the world looks the way the player left it.
- **Without a save:** a random scene, at a random hour and weather from its own lists.
- **On the Load Game screen:** the panorama also takes the pictures of the saves. For each save it shows a scene of the save's town, at the save's time and weather, so every town needs at least one scene; a save from a town without one has no picture.
- The scene shown last time is skipped when there is another one to choose (remembered in `ParallaxHUD/state.json`).
- The clock stands still while the start screen is on.

If `scenes.json` is missing or has no valid scene, a built-in scene of Downtown Los Santos is used. Problems are written to `ParallaxHUD.log`.

## Format

```jsonc
{
  "scenes": [
    {
      "id": "ls-grove-street",          // unique, lower case with dashes
      "city": "ls",                     // "ls", "sf", "lv" or "country"
      "player": [2495, -1670, 100],     // where the hidden player waits; the world loads around it
      "hours": [7, 21],                 // optional: first and last hour, may wrap past midnight ([21, 4])
      "weather": ["sunny_la"],          // optional: defaults to the town's usual weather
      "views": {
        "main":  { "position": [x, y, z], "lookAt": [x, y, z] },
        "story": { "position": [x, y, z], "lookAt": [x, y, z] }
      }
    }
  ]
}
```

The mod accepts comments (`//`), but `scenes.json` in the repository has to be plain JSON: CI checks it with `jq`. Positions are game coordinates in metres.

- **`player`** has to be near both shots: collision, buildings, traffic and pedestrians load around the player. High above the area works; the player is hidden and doesn't fall.
- **`views`** has one shot per start screen page. The camera flies between them when the page changes, so shots of one scene should be close enough for a short flight.

Weather names: `extrasunny_la`, `sunny_la`, `extrasunny_smog_la`, `sunny_smog_la`, `cloudy_la`, `sunny_sf`, `extrasunny_sf`, `cloudy_sf`, `rainy_sf`, `foggy_sf`, `sunny_vegas`, `extrasunny_vegas`, `cloudy_vegas`, `extrasunny_countryside`, `sunny_countryside`, `cloudy_countryside`, `rainy_countryside`, `extrasunny_desert`, `sunny_desert`, `sandstorm_desert`.

## Making scenes

Debug builds read `assets/scenes.json` straight from the repository and add three keys:

| Key | What it does |
|---|---|
| **F8** | Captures the current camera shot: copied to the clipboard as `{ "position": …, "lookAt": … }`, and written to the log with the town, the player's position, the time and the weather. Works in normal play too. |
| **F6** | On the start screen: reads `scenes.json` again and shows the current scene with your changes. |
| **F7** | On the start screen: shows the next scene in the file. |

A typical round:

1. Play the game (Continue on the start screen) and find a view. A helicopter or a jetpack helps for views from above.
2. Press **F8** and paste the shot into a scene's `main` or `story`. Use the `player` position from the log as a starting point.
3. Restart the game, or press **F6** on the start screen, to see the scene.
