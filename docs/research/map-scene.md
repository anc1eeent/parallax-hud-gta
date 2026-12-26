# Research: a 3D map from the game's own files

**Question:** can the map of San Andreas look like the map of GTA 6, as one 3D scene made only from the files the player already has?

**Answer:** yes, go on. A prototype draws the whole state in the game, from a flat view of the map down to single streets, at 87 to 159 FPS. The scene is made from the game's visible models, its road network and its water. Making it takes a while, so the mod does it once, in the background, and keeps the result in a file.

The prototype has since become the map itself:

| Folder | What is there |
|---|---|
| `src/core/files` | Readers for the game's files |
| `src/core/bake` | Tools for pictures, meshes and polygons, and the writer of the scene file |
| `src/games/sa/bake` | The baker: what makes a map of San Andreas out of the game's files |
| `src/core/map` | The scene, the camera and the renderer |
| `src/games/sa/map` | The screen that the pause menu opens, and what starts the baker |

The scene itself is never in the repository or in a release, because it is derived from the game's files. Without it, the pause menu opens the stock map.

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
| `.txd` in `gta3.img` | The average color of every texture, which helps to tell surfaces apart, and the see-through patterns of bars, for bridges, masts and cranes |
| `NODES*.DAT` in `gta3.img` | The road network: lanes, highways, footpaths |
| `data/paths/tracks*.dat` | The railways |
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
| File | 112 MB, 596 tiles, three levels of detail. The format is described in `src/core/map/SceneFormat.h` |
| Loading in the game | 0.25 s |
| Whole state in view | About 400 thousand triangles |
| A city from 1 km | About 190 to 270 thousand triangles |
| Light | One gray picture, 4096 x 4096, with the relief, the soft shade beside buildings and their shadows |
| Exact ground | The part `SURF`: a height for every 8 meters. Marks, borders and the route stand on it |
| Roads | The part `ROAD`: 2,146 junctions and 2,952 roads, for the route to the waypoint |

What the game adds to the scene is in [map-contents.md](map-contents.md).

## Making it

The first scenes came from research scripts in Python. The baker does the same work in C++, in new ways where the old ones took too long. Both were measured on the same two slow processor cores:

| | Scripts | Baker, 64-bit | Baker, 32-bit as in the game |
|---|---|---|---|
| Time | 407 s | 42 s | 63 s |
| Memory at the peak | 5.9 GB | 0.6 GB | 0.6 GB |

| Step | Share of the time |
|---|---|
| Finding which faces can be seen | 29 % |
| Cutting the land into its colors, and simplifying it | 17 % |
| Lines and outlines of roads | 13 % |
| Colors of the land | 10 % |
| The ground: what can be reached from the roads | 10 % |
| The light | 9 % |
| Everything else | 12 % |

Nearly all steps work in square pieces of the map and use every core, so a computer with eight fast ones needs a fraction of that time. The result is the same to the last byte, however many cores there are.

**Decision:** the baker is a part of the mod and runs inside the game. The first plan was a separate 64-bit program, because the scripts needed far more memory than a 32-bit game can have. With 0.6 GB that reason is gone, and so are the drawbacks: a second program for the player to trust, for virus scanners to stop, and for the mod to start, watch and end.

**What protects the game while it runs:**

- The threads have a low priority and leave one core free, so the game stays playable.
- It only begins if the game's process has 850 MB of addresses left. The largest single piece that it asks for has 86 MB, so gaps between other things are enough. If memory still runs out, the work ends and the stock map stays.
- The file gets its name when it is complete. A game that is closed halfway leaves nothing behind that the map could open.
- If the game itself goes down three times during the work, the mod stops trying until the mod or the game's files change.
- Every reason why there is no 3D map is in `ParallaxHUD.log`, with the time that each step took.

**When the map is made again:** the file remembers a number made from the sizes and times of the game's map files and from the version of the baker, `kBakerVersion` in `Baker.cpp`. If one of them changes, the number does.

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

- Speed on a weak PC, of the map and of making it, and Alt+Tab with the map open.
- Games with a changed map. New files in the game's own archives are seen. Models that Mod Loader puts in place of the game's are not: the map then shows the original ones.
