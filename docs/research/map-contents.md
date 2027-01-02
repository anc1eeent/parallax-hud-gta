# Research: what lies on the map

**Question:** the stock map shows marks, names, gang territories, a waypoint and a fog over unseen places. Where does the game keep all this, and how can our map show the same in the style of GTA 6?

**Answer:** everything is in the game's memory and can be read when the map opens. The game is paused then, so nothing changes until it closes, except the waypoint, which the player sets on the map itself. Only the route is new: the stock game has none, so the road network comes with the scene (see [map-scene.md](map-scene.md)).

Addresses are for GTA SA 1.0 US. The rules come from the game itself; gta-reversed has no license and is used as a reference only.

![A city with marks, names, territories and a route](../design/map-city.jpg)

---

## Zones

The game has 379 rectangles with a name ("navigation zones", `0xBA3798`, 0x20 bytes each, their number at `0xBA3794`). The first one is the whole state. `CZone` in plugin-sdk has a wrong size, so the mod has its own structure.

- A place belongs to the smallest rectangle around it. The game compares them by the sum of two sides, and so does the mod.
- Rectangles with the same text key are one district: 170 names in all.
- Cities and counties are the districts of more than 2 km². The map shows only them from more than 4 km above the ground, and only the smaller ones below that.
- A district that is mostly water has a blue name.
- The border under the ring goes around the visible part of a district, without the smaller districts on top of it. A county keeps all of its land.
- The name stands where the district is the farthest from its borders.

Names keep their size at every zoom, so there is room for more of them near the ground. The larger district goes first. Names keep away from each other, from icons and from the texts around the map: a name steps aside, or fades out if there is no room at all.

## Marks

`CRadar::ms_RadarTrace` (`0xBA86F0`) has 175 places for marks. The mod reads them by the rules of the stock map:

| Rule | Where it comes from |
|---|---|
| Only marks for the map: "blip only" or "both" | `m_nBlipDisplay` |
| No marks at all when a script hides them, or when the player is off the map | `CTheScripts::HideAllFrontEndMapBlips`, `bPlayerIsOffTheMap` |
| No contact points during a mission | `BLIP_CONTACTPOINT`, `IsPlayerOnAMission` |
| Shops and the like only where the player has been, or after 80 squares of the state | `m_bShortRange` |
| The place of a car, a person, an object or a pickup is where it is now | the pools of the game |
| Someone inside a building is at its door | `CEntryExit` |

Every radar sprite has an icon of our own, drawn by `tools/art/map_icons.py`, and belongs to a section of the index. Marks without a sprite become colored diamonds. Names come from the texts of the stock legend, `LG_01` to `LG_67`, so they are in the game's language.

Icons keep their size too. A mark that is closer to a more important one than 33 rows of a 1080p screen becomes a small square, and grows back into an icon when the camera comes closer. The distances between marks are measured once, in meters, so nothing has to be compared while the map moves.

The index at the left shows one section at a time, then one kind of place, then a single place. The map flies to the place and hides everything that is not in the list.

![The index](../design/map-index.jpg)

## Waypoint and route

The waypoint is the game's own: a mark with the sprite `RADAR_SPRITE_WAYPOINT` whose handle is in `CMenuManager::m_nTargetBlipIndex`. The radar shows it as well.

- The road network has 2,139 junctions and 2,945 roads from the game's path nodes. The course of a road is the middle of the one that is drawn, not a line from node to node.
- In the nodes' links (`m_naviNodes`), bits 8 to 10 are the lanes **towards** the node that the link belongs to, bits 11 to 13 the lanes away from it. Checked on the map: with this reading, the opposite carriageway is on the left in 11,908 of 13,039 cases, and traffic drives on the right.
- The search is A*. Driving against a one-way road counts eight times its length, which leaves it for places without any other way out.
- The line starts at the player, goes straight to the nearest road and leaves the last road where it is the nearest to the waypoint. If the way to the roads is longer than the way to the waypoint, the whole line is straight.
- 44 of the roads are in 25 pieces that nothing connects to the others, most of them paths over fields. So both ends of the line are searched in the same piece: the one that is the nearest to both places together.
- It takes about a millisecond, once for every new waypoint.

## Territories

They exist after the gang wars have begun (`CGangWars::bGangWarsActive`). For every zone the game has a `CZoneInfo` (`0xBA1DF0`; plugin-sdk has the structure, but not the array) with the strength of each gang, a color that is mixed from them, and two bits for the radar: hidden, shown, or flashing because of an attack. The map uses the colors at 60 % of their strength. Every zone is won or lost alone, so each has its own frame, also beside zones of the same gang. Their sizes are those of the stock map, which also lets some of them reach into the sea.

The key **G**, or L1 on a gamepad, hides the territories and shows them again. The choice is kept in `ParallaxHUD/settings.json`.

## Fog

The game remembers which of 10 x 10 squares, 600 meters wide, the player has been to: `0xBA3730`, one byte each, their number at `0xBA372C`. It writes them down every five seconds, and not in interiors. The stock map covers the other squares with a flat color, over the territories and under the marks, until 80 squares are open.

Our fog lies over the same squares. Its edges are bent by a net with corners that are moved at random, always in the same way, and then blurred. The sea next to a visited square is clear for about half a kilometer, and so is the square around the player, even if the game hasn't written it down yet.

![Fog](../design/map-fog.jpg)

The option **Map Fog** in the settings turns it off, and shows all shops as well.

## Drawing it

- Territories and fog are one picture over the map, 1024 x 1024 pixels for 8,192 meters, that the video card lays over everything as a second texture. It is made once, when the map opens. Roads and buildings under dense fog are not drawn at all.
- Borders and the route are bands of triangles that face the camera and have the same width everywhere. They are drawn into the picture of the scene, so a map that stands still doesn't draw them again. Behind buildings they are faint.
- All icons are drawn from one texture in one call, and so is each text with its outline. Everything over the scene takes 50 to 100 calls, most of them with the index open.
- `RwIm2DRenderIndexedPrimitive` drops a call with more than 10,000 indices or 9,362 corners without an error (`0x7FBD30`), so large calls are split.
