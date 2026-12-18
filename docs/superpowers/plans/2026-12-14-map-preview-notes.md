# Phase 4.7 notes: measurements and decisions made while building

Companion to `2026-12-14-map-preview.md`. The PR summarises these.

## Task 5: warnings on the real maps (2026-12-17)

`MapPreviewTest.RealMapsBuildWithoutErrors` builds every map except `GENERATED_*`. No map has an
error. Warnings:

| Map | Draw order | Tall prop (pops in) | Warp |
| --- | --- | --- | --- |
| HallWay12 | 2 | | |
| NTUT | 2 | 3 | |
| TechBuilding | 2 | | |
| level | 1 | | |
| side1 | 1 | | |
| all others | | | |

The warp checks first reported 6 "landing cell is not walkable" hits. All 6 were false
positives, and both rules are now covered by tests:
- **5 were landings on a door (990).** Warps into a building put the player on its door cell, and
  they step off into the room (e.g. `PokeMart_props.csv` line 10). This is the convention, so a
  landing on a 990 is accepted (`MapPreviewTest.LandingOnADoorIsFine`).
- **1 was `GENERATED_CAVE 4 2 -> level 51 14`.** That line is never used: when the player enters
  the generated cave, `App::HandleOverworldWarping` records where they came in and sends them back
  there. Warps out of `GENERATED_*` maps are not checked
  (`MapPreviewTest.WarpsOutOfGeneratedMapsAreNotChecked`).

The source checks ("not walkable", "no door next to it") had no hits.

**Decision (spec §2):** with no false positives left, the warp checks become **errors in
`CheckAll()`** in Task 7.

## Tasks 6-7: speed and `--check` warnings (2026-12-18)

`--map-image NTUT` (50x67 cells, 827x1798 px), Debug build on Windows: about 0.9 s, of which about
0.4 s is SDL_image writing the PNG (its code is unoptimised in Debug). The first version took 2.3 s:
it asked the disk for an image's time once per tile, and its pixel loops ran unoptimised. Images are
now looked up once per picture, and `CMakeLists.txt` compiles the preview's files with `-O2` in Debug.
The spec's 0.3 s target is not met for the PNG; the viewer window (task 9) doesn't write one.
The palette takes about 2.6 s and is only redrawn when the data or an image changed.

`--check` lists 3 tall-prop warnings (554, 559, 562), not the 1 the spec expected. They are warnings,
so `--check` still passes.

## Task 8: the preview next to the running game (2026-12-18)

A play script with `--no-grade` warped to 3 cells on StartLab and 3 on NTUT and dumped the screen;
each dump was compared pixel by pixel with `--map-image MAP --scale 4 --no-grade --plain`.

**Found and fixed:** every NPC was drawn 24 px too low. `Character`'s constructor adds 24 to the
position it is given (`Character.cpp:6`), which the design had missed; the moving car (a `Vehicle`,
so a `Character`) had the same error. `MapCatalog` now includes it, tested against the real
`Character` class. With it, PokeMart gets 1 more draw-order warning (a correct one: 9 in total).

After the fix the only differences are the player and one-pixel lines along some edges (the cell
pitch is 63.9 px, so OpenGL and the preview round differently; §3.1 says this isn't promised).
1.0-7.2% of pixels differ by more than 24/255, all of them such lines or the player.

**Status-bar button:** `actboy168.tasks` (0.16.1, March 2025) shows tasks as buttons. It is set up in
`tasks.json` itself (`options.statusbar`), and `filePattern` shows a button only for map files, so no
`.vscode/settings.json` is needed.

## Task 9: the viewer window (2026-12-18)

- It has its own event loop instead of `Context::Update`: PTSD gives events either to ImGui or to the
  game depending on where the mouse is, so closing the window could be missed.
- It starts without the legend (hovering says the same) and draws only when something changed.
- Saving a CSV was shown 0.82 s later on StartLab (Debug build).
- Lock: process ids are reused, so a lock counts only if that process is an RPGEngine program.
- `tools/viewer_copy.cmake` copies the exe; if a viewer is open and the build is newer, it keeps the
  old copy and says so instead of failing.
- Checked by hand on Windows: redraw after a save, a broken cell, switching maps from a second
  launch, rebuilding the game while it is open, closing; and, with mouse events fed in through SDL,
  hover, clicking a problem, zoom and dragging. **A person should check** how zooming and dragging
  feel, and the status-bar button in VS Code.

## Final review (2026-12-18)

A fresh reviewer found no critical problems and five important ones, all fixed test-first: a map made
while the viewer is open can be opened; odd but valid JSON values are errors instead of crashes; empty
cells and short rows are reported in their own file, line and column; `--check` and `--map-image` read
the CSVs with the same code; a corrupt NPC image is an error. Left for later:

- `--map-image`'s exit code can include palette problems, but only when the palette is redrawn.
- A syntax error in `props.json` also lists every prop on the map as an unknown id.
- JSON problems without a known entry point to line 1.
- A broken `display.json` redraws the viewer without the grade instead of keeping the last picture.
- `sightDirection` must be written `Left`, not `left`, for the preview to draw it the right way.
- A minimised viewer isn't restored by the button; asking for the map already shown resets the zoom.
- A huge offset typo makes a huge picture (slow, no error).
- Two viewers started at the same instant can both open.
- `DepthOrderTest` compares two copies of the rule, so it doesn't notice a change in the game (phase 4.8).

## After two people used it (2026-12-18, `phase4.7/map-tools`)

A newcomer built a room and a designer built `ExamOffice`. What changed, and why it is the way it is:

- **Warps** are judged in one place, `MapChecks`. Before, a warp to a missing map or outside a map
  was only in `--check`. Messages moved from the CSV to the line in `connections.txt`. Cells of a map
  whose layers are broken aren't judged, so missing rows don't cause warp errors.
- **Covers** means at least a tenth of the cell has visible pixels. 1-pixel rims are common
  (chairs, building edges) and filled the list with cells nobody would block.
- Pointing at a cell isn't enough while typing in VS Code, so a click pins the cell.
- **The screen** is 1280x720 at 4 screen pixels per art pixel, the player in the middle, also at map
  edges: 19x11 whole cells. In ExamOffice the player enters at `8,8` and sees rows 3-9, so the
  folder at `8,1` is off-screen.
- An NPC with `"visible": false` still blocks and talks (`NPC::IsActive` looks only at `visibleIf`).

Warnings on the real maps (21, without `GENERATED_CAVE`):

| Warning | Hits | Which | Narrowed |
| --- | --- | --- | --- |
| door no warp uses | 2 | NTUT 42,33; maze 3,1 | not if no cell beside it is walkable (FirstRoute had 2 such), or if a warp of that map has an error |
| two warps from one cell | 0 | | |
| no way back | 0 | | any chain of warps counts as a way back (the lifts go round in a circle) |
| no music | 4 | church, exampleMap, maze, side1 | only if the music changes on the way in (PlayerHouse plays what StartTown plays) |
| can't be reached | 0 | | not for NPCs that walk, walk up, or say nothing; conditional NPCs and items don't block; a `warp` effect is a way in |

Left for later:

- The real hits above are leftovers of the old world; the maps weren't changed.
- A room that can be left by another route isn't reported when one of its return warps is missing.
- `--map-image`'s legend doesn't explain the marks; `docs/CONTENT.md` does.
