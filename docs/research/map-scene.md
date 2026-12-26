# Research: a 3D map from the game's own files

**Question:** can the map of San Andreas look like the map of GTA 6, as one 3D scene made only from the files the player already has?

**Answer:** yes, go on. A prototype draws the whole state in the game, from a flat view of the map down to single streets, at 87 to 159 FPS. The scene is made from the game's visible models, its road network and its water. Making it takes minutes and several gigabytes of memory, so that happens once, in a separate program, and the result is kept in a file.

The prototype has since become the map itself: the scene, the camera and the renderer are in `src/core/map`, the screen that the pause menu opens is in `src/games/sa/map`. The scripts that make the scene are not in the repository yet, and neither is the scene, because it is derived from the game's files. Without it, the pause menu opens the stock map.

Addresses are for GTA SA 1.0 US.

![Los Santos from above](../images/map-los-santos.jpg)

| Eastern Los Santos | San Fierro | Blueberry |
|---|---|---|
| ![Eastern Los Santos](../images/map-los-santos-streets.jpg) | ![San Fierro](../images/map-san-fierro.jpg) | ![Blueberry](../images/map-blueberry.jpg) |

---

## Which files are needed

| File | What the map takes from it |
|---|---|
| `data/gta.dat` | The list of the other map files |
| IDE files | Ids and names of the models, and the hours when an object is shown |
| IPL files, text and binary (in `gta3.img`) | Places and rotations of the objects, and the doors the player can enter |
| `.dff` in `gta3.img` | Shapes of the models and the names of their textures |
| `.txd` in `gta3.img` | Only the see-through patterns of bars, for bridges, masts and cranes |
| `NODES*.DAT` | The road network: lanes, highways, footpaths |
| `data/water.dat` | The sea, lakes, rivers and pools |

- Rotations in IPL files are conjugated quaternions.
- Four IPL files are only switched on by scripts (`truthsfarm`, `crack`, `carter`, `barriers`) and are left out. So are interiors, and objects that aren't shown at noon.

## Collision or visible models

The first two scenes were made from collision, because it is light and every triangle has a surface type. The visible models won:

| | Collision | Visible models |
|---|---|---|
| Triangles taken | 1.52 million | 4.07 million in 12,133 placed models |
| Cables, masts, stairs, facades | Missing | There |
| Kind of surface | A type, but `DEFAULT` for many roads, rocks and buildings alike | The name of the texture, clearer in most places |

The game's LOD models are left out.

## Telling things apart

No single sign is enough, so the rules combine several:

| Thing | Rule |
|---|---|
| Ground | Can be reached from the road and footpath nodes without a vertical step, and has a ground texture |
| Bridge | A made surface 3.5 m or more above other ground, or over water |
| Building, rock, concrete, bars | By connected parts of a model: share of roofs and walls, names of textures, height above the ground |
| Kind of land | 12 kinds by texture. The ground is cut along their borders, so every triangle has one color and the borders stay sharp |
| Road | A strip along the road network, as wide as the real tarmac there. The nodes alone give a wrong width |
| Highway | The game's flag, or a long one-way road with two lanes or more and few crossings |
| Tunnel | A road deep under the ground: dashes |
| Left out | Poles, fences, garden walls, advertisements, wires, plants. No trees, as on the map of GTA 6 |

Two things that don't work:

- **Coloring the game's own triangles.** Roads and plots share large triangles, so every border looks like a saw.
- **A picture of the land from above.** It turns to blur when the camera comes near.

## The scene

| | |
|---|---|
| File | 119 MB, 596 tiles, three levels of detail |
| Loading in the game | 0.25 s |
| Whole state in view | About 400 thousand triangles |
| A city from 1 km | About 200 thousand triangles |
| Light | One gray picture, 4096 x 4096, with the relief, the soft shade beside buildings and their shadows |
| Exact ground | The part `SURF`: a height for every 8 meters. Marks, borders and the route stand on it |
| Roads | The part `ROAD`: 2,142 junctions and 2,948 roads, for the route to the waypoint |

Both parts are at the end of the file and may be missing. Without `ROAD` the route is a straight line, without `SURF` things stand on the smoother ground that the camera uses. What the game adds to the scene is in [map-contents.md](map-contents.md).

## Making it

Measured with the research scripts, in Python with small C helpers, on two processor cores and without reading the game's archives:

| | |
|---|---|
| Time | 407 s |
| Memory at the peak | 5.9 GB |
| Slowest steps | Finding which faces can be seen (94 s), cutting the ground (81 s), kinds of land (59 s), outlines of roads (46 s) |

**Decision:** the scene is made by a separate 64-bit program that the mod starts, not inside the game. The game is a 32-bit process with 4 GB of addresses at most, shared with everything it has loaded. A separate program can also use every core, and if it fails, the game goes on.

Two runs of the scripts gave files that differ slightly (less than 1 KB in size), so a cache has to be checked by the game's files and the version of the format, not by the scene itself.

## Drawing it

- Direct3D 9 without shaders: colors in the corners of the triangles, and the light picture over everything flat.
- The map has its own surface with up to 8 samples per pixel, so its edges are smooth whatever the game's anti-aliasing is set to.
- While the map is open, the game is paused and its hidden world isn't drawn. The pause menu does both by itself, so the map screen needs no hooks of its own. The prototype was opened over the running game and hooked `CGame::Process` (`0x53BEE0`), `CRenderer::ConstructRenderList` (`0x5556E0`), `CRenderer::PreRender` (`0x553910`), `RenderScene` (`0x53DF40`), `RenderEffects` (`0x53E170`) and `psCameraShowRaster` (`0x745240`).
- A map that stands still keeps its last picture.

Measured in the game: Debug build, full screen, 1920x1200, GeForce RTX 3050 6 GB Laptop, over the start screen.

| | |
|---|---|
| Map on the processor | 0.2 to 0.8 ms |
| Map on the video card | 0.9 to 2.7 ms |
| FPS | About 156, and about 105 while recording a video |

In a borderless window the same PC stopped at 82 and 55 FPS, a half and a third of the 165 Hz of its screen.

## Known flaws

- Canopies hang without their posts, and railways end at tunnels without dashes.
- Some rocks show sharp light and dark triangles, for example beside Blueberry and under the Vinewood sign.

## Open questions

- How fast the program that makes the scene can be in C++, and how much memory it needs then.
- Speed on a weak PC, and Alt+Tab with the map open.
- Games with a changed map.
