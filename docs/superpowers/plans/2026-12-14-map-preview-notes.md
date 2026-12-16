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
