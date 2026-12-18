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
