# Art

## Decision (2026-12-13)

The game keeps the **current look and dimensions**: 16 px tiles drawn at 4×, characters 16×24
with 4 directions × 3 frames, the existing prop sizes, and the noir colour grade
(`Resources/data/display.json`) over every frame. Kenney *RPG Urban* and Kenney *1-Bit* were
tried in the engine (StartTown redrawn in each, same pixel sizes) and not chosen: Urban's
characters are 16×16 (people a third shorter), 1-Bit has one frame per character and a very
different look.

## Why the art still has to be replaced

The current sprites come from the Pokémon-based project this repo started as, in the style of
the Pokémon games (and some are Pokémon things outright: Poké Balls, the Poké Mart, the gym,
Professor Oak). The grade changes their colour, not where they come from. A game made from
this engine needs **original art**, drawn to the same sizes so nothing about the balance
changes. Replace file for file:

- **Same file name and exact pixel size** as the image it replaces (the tables below). Then no
  code, map or data changes, and collision, doors and offsets stay right.
- Characters: 16×24, frames `_Down`, `_Down2`, `_Down3` (and Up/Left/Right) for NPCs;
  `character_000`–`011` and `run1`–`12` for the player (order in `engine/src/Player.cpp`).
- Colours are free (the grade turns them gray), but keep value contrast: what reads in gray is
  light against dark. Check with a play-script screenshot, not the raw file.
- Record each new asset's author/source and licence in `Resources/CREDITS.md`.
- Start with the rows marked **Pokémon-specific**, then the player and NPCs, then buildings.
- `RPGEngine --check` and the play scripts must still pass (a missing or misnamed image fails
  the screenshot check).

Regenerate the tables with `python tools/art_inventory.py` after adding or removing images.

## Replaced so far

`tools/draw_sprites.py` draws original sprites as text grids (one character per pixel) and
writes them at the game's sizes; edit the grids and run it again to change them. The Chief is
the exception: it is the officer sprite (`Security1_*`) with a darker uniform, grey hair and a
moustache, so it is still old art and has to be redrawn along with `Security1`.

| New | Replaces | Used by |
| --- | --- | --- |
| `npcs/Chief_*.png` (16×24, 12 frames; from `Security1_*`) | `Oak_*` | NPC 119 (the Chief), NPC 134 |
| `npcs/CaseFile_Down.png` (16×16) | `PokeBall_Down` | NPCs 116–118, 136 (case files on the table) |
| `props/FilingCabinet.png` (16×32) | `PokemonPC` | prop 89 |
| `props/StudentCard.png` (16×16) | `props/PokeBall.png` | the StudentCard item lying on a map |


## Images in use

### Player (24)

| File | Size (px) | Used on | Note |
| --- | --- | --- | --- |
| `player/character_000.png` | 16×24 | all |  |
| `player/character_001.png` | 16×24 | all |  |
| `player/character_002.png` | 16×24 | all |  |
| `player/character_003.png` | 16×24 | all |  |
| `player/character_004.png` | 16×24 | all |  |
| `player/character_005.png` | 16×24 | all |  |
| `player/character_006.png` | 16×24 | all |  |
| `player/character_007.png` | 16×24 | all |  |
| `player/character_008.png` | 16×24 | all |  |
| `player/character_009.png` | 16×24 | all |  |
| `player/character_010.png` | 16×24 | all |  |
| `player/character_011.png` | 16×24 | all |  |
| `player/run1.png` | 16×24 | all |  |
| `player/run10.png` | 16×24 | all |  |
| `player/run11.png` | 16×24 | all |  |
| `player/run12.png` | 16×24 | all |  |
| `player/run2.png` | 16×24 | all |  |
| `player/run3.png` | 16×24 | all |  |
| `player/run4.png` | 16×24 | all |  |
| `player/run5.png` | 16×24 | all |  |
| `player/run6.png` | 16×24 | all |  |
| `player/run7.png` | 16×24 | all |  |
| `player/run8.png` | 16×24 | all |  |
| `player/run9.png` | 16×24 | all |  |

### NPCs (104)

| File | Size (px) | Used on | Note |
| --- | --- | --- | --- |
| `npcs/BaldingGuy_Down.png` | 16×24 | StartTown, level | NPC 125, NPC 130 |
| `npcs/BaldingGuy_Left.png` | 16×24 | StartTown, level | NPC 125, NPC 130 |
| `npcs/BaldingGuy_Right.png` | 16×24 | StartTown, level | NPC 125, NPC 130 |
| `npcs/BaldingGuy_Up.png` | 16×24 | StartTown, level | NPC 125, NPC 130 |
| `npcs/Bed_Down.png` | 25×36 | PlayerHouse2F | NPC 123 |
| `npcs/Bill_Down.png` | 16×24 | NTUT | NPC 137 |
| `npcs/Bill_Left.png` | 16×24 | NTUT | NPC 137 |
| `npcs/Bill_Right.png` | 16×24 | NTUT | NPC 137 |
| `npcs/Bill_Up.png` | 16×24 | NTUT | NPC 137 |
| `npcs/Brock_Down.png` | 16×24 | NTUT | NPC 109 |
| `npcs/Brock_Left.png` | 16×24 | NTUT | NPC 109 |
| `npcs/Brock_Right.png` | 16×24 | NTUT | NPC 109 |
| `npcs/Brock_Up.png` | 16×24 | NTUT | NPC 109 |
| `npcs/CaseFile_Down.png` | 16×16 | ExamOffice, StartLab | NPC 116, NPC 117, NPC 118, NPC 136, NPC 143, NPC 144, NPC 145 |
| `npcs/Chief_Down.png` | 16×24 | NTUT, StartLab | NPC 119, NPC 134 |
| `npcs/Chief_Down2.png` | 16×24 | NTUT, StartLab | NPC 119, NPC 134 |
| `npcs/Chief_Down3.png` | 16×24 | NTUT, StartLab | NPC 119, NPC 134 |
| `npcs/Chief_Left.png` | 16×24 | NTUT, StartLab | NPC 119, NPC 134 |
| `npcs/Chief_Left2.png` | 16×24 | NTUT, StartLab | NPC 119, NPC 134 |
| `npcs/Chief_Left3.png` | 16×24 | NTUT, StartLab | NPC 119, NPC 134 |
| `npcs/Chief_Right.png` | 16×24 | NTUT, StartLab | NPC 119, NPC 134 |
| `npcs/Chief_Right2.png` | 16×24 | NTUT, StartLab | NPC 119, NPC 134 |
| `npcs/Chief_Right3.png` | 16×24 | NTUT, StartLab | NPC 119, NPC 134 |
| `npcs/Chief_Up.png` | 16×24 | NTUT, StartLab | NPC 119, NPC 134 |
| `npcs/Chief_Up2.png` | 16×24 | NTUT, StartLab | NPC 119, NPC 134 |
| `npcs/Chief_Up3.png` | 16×24 | NTUT, StartLab | NPC 119, NPC 134 |
| `npcs/EvilBoss_Down.png` | 16×24 | woodB1 | NPC 128 |
| `npcs/EvilBoss_Left.png` | 16×24 | woodB1 | NPC 128 |
| `npcs/EvilBoss_Right.png` | 16×24 | woodB1 | NPC 128 |
| `npcs/EvilBoss_Right2.png` | 16×24 | woodB1 | NPC 128 |
| `npcs/EvilBoss_Right3.png` | 16×24 | woodB1 | NPC 128 |
| `npcs/EvilBoss_Up.png` | 16×24 | woodB1 | NPC 128 |
| `npcs/Grant_Down.png` | 16×24 | NTUT | NPC 110 |
| `npcs/Grant_Left.png` | 16×24 | NTUT | NPC 110 |
| `npcs/Grant_Right.png` | 16×24 | NTUT | NPC 110 |
| `npcs/Grant_Up.png` | 16×24 | NTUT | NPC 110 |
| `npcs/Grunt_Down.png` | 16×24 | level, wood | NPC 124, NPC 127, NPC 132 |
| `npcs/Grunt_Down2.png` | 16×24 | level, wood | NPC 124, NPC 127, NPC 132 |
| `npcs/Grunt_Down3.png` | 16×24 | level, wood | NPC 124, NPC 127, NPC 132 |
| `npcs/Grunt_Left.png` | 16×24 | level, wood | NPC 124, NPC 127, NPC 132 |
| `npcs/Grunt_Left2.png` | 16×24 | level, wood | NPC 124, NPC 127, NPC 132 |
| `npcs/Grunt_Left3.png` | 16×24 | level, wood | NPC 124, NPC 127, NPC 132 |
| `npcs/Grunt_Right.png` | 16×24 | level, wood | NPC 124, NPC 127, NPC 132 |
| `npcs/Grunt_Right2.png` | 16×24 | level, wood | NPC 124, NPC 127, NPC 132 |
| `npcs/Grunt_Right3.png` | 16×24 | level, wood | NPC 124, NPC 127, NPC 132 |
| `npcs/Grunt_Up.png` | 16×24 | level, wood | NPC 124, NPC 127, NPC 132 |
| `npcs/Grunt_Up2.png` | 16×24 | level, wood | NPC 124, NPC 127, NPC 132 |
| `npcs/Grunt_Up3.png` | 16×24 | level, wood | NPC 124, NPC 127, NPC 132 |
| `npcs/Nurse_Down.png` | 16×24 | inside | NPC 100 |
| `npcs/Nurse_Left.png` | 16×24 | inside | NPC 100 |
| `npcs/Nurse_Nod.png` | 16×24 | inside | NPC 100 |
| `npcs/Nurse_Right.png` | 16×24 | inside | NPC 100 |
| `npcs/Nurse_Up.png` | 16×24 | inside | NPC 100 |
| `npcs/Professor_Down.png` | 16×24 | Class12F | NPC 140 |
| `npcs/Sailor_Down.png` | 16×24 | StartTown, level | NPC 114, NPC 115 |
| `npcs/Sailor_Left.png` | 16×24 | StartTown, level | NPC 114, NPC 115 |
| `npcs/Sailor_Right.png` | 16×24 | StartTown, level | NPC 114, NPC 115 |
| `npcs/Sailor_Up.png` | 16×24 | StartTown, level | NPC 114, NPC 115 |
| `npcs/Security1_Down.png` | 16×24 | ExamOffice, NTUT, level | NPC 105, NPC 107, NPC 141 |
| `npcs/Security1_Down2.png` | 16×24 | ExamOffice, NTUT, level | NPC 105, NPC 107, NPC 141 |
| `npcs/Security1_Down3.png` | 16×24 | ExamOffice, NTUT, level | NPC 105, NPC 107, NPC 141 |
| `npcs/Security1_Left.png` | 16×24 | ExamOffice, NTUT, level | NPC 105, NPC 107, NPC 141 |
| `npcs/Security1_Left2.png` | 16×24 | ExamOffice, NTUT, level | NPC 105, NPC 107, NPC 141 |
| `npcs/Security1_Left3.png` | 16×24 | ExamOffice, NTUT, level | NPC 105, NPC 107, NPC 141 |
| `npcs/Security1_Right.png` | 16×24 | ExamOffice, NTUT, level | NPC 105, NPC 107, NPC 141 |
| `npcs/Security1_Right2.png` | 16×24 | ExamOffice, NTUT, level | NPC 105, NPC 107, NPC 141 |
| `npcs/Security1_Right3.png` | 16×24 | ExamOffice, NTUT, level | NPC 105, NPC 107, NPC 141 |
| `npcs/Security1_Up.png` | 16×24 | ExamOffice, NTUT, level | NPC 105, NPC 107, NPC 141 |
| `npcs/Security1_Up2.png` | 16×24 | ExamOffice, NTUT, level | NPC 105, NPC 107, NPC 141 |
| `npcs/Security1_Up3.png` | 16×24 | ExamOffice, NTUT, level | NPC 105, NPC 107, NPC 141 |
| `npcs/ShopKeeper_Down.png` | 16×24 | NTUT, PokeMart | NPC 102, NPC 104, NPC 112 |
| `npcs/ShopKeeper_Left.png` | 16×24 | NTUT, PokeMart | NPC 102, NPC 104, NPC 112 |
| `npcs/ShopKeeper_Right.png` | 16×24 | NTUT, PokeMart | NPC 102, NPC 104, NPC 112 |
| `npcs/ShopKeeper_Up.png` | 16×24 | NTUT, PokeMart | NPC 102, NPC 104, NPC 112 |
| `npcs/Sign_Down.png` | 16×16 | StartTown | NPC 129 |
| `npcs/Student1_Down.png` | 16×24 | ElevatorU, NTUT, level | NPC 106, NPC 126 |
| `npcs/Student1_Left.png` | 16×24 | ElevatorU, NTUT, level | NPC 106, NPC 126 |
| `npcs/Student1_Right.png` | 16×24 | ElevatorU, NTUT, level | NPC 106, NPC 126 |
| `npcs/Student1_Up.png` | 16×24 | ElevatorU, NTUT, level | NPC 106, NPC 126 |
| `npcs/Student2_Down.png` | 16×24 | NTUT, maze | NPC 103, NPC 133 |
| `npcs/Student2_Down2.png` | 16×24 | NTUT, maze | NPC 103, NPC 133 |
| `npcs/Student2_Down3.png` | 16×24 | NTUT, maze | NPC 103, NPC 133 |
| `npcs/Student2_Left.png` | 16×24 | NTUT, maze | NPC 103, NPC 133 |
| `npcs/Student2_Left2.png` | 16×24 | NTUT, maze | NPC 103, NPC 133 |
| `npcs/Student2_Left3.png` | 16×24 | NTUT, maze | NPC 103, NPC 133 |
| `npcs/Student2_Right.png` | 16×24 | NTUT, maze | NPC 103, NPC 133 |
| `npcs/Student2_Right2.png` | 16×24 | NTUT, maze | NPC 103, NPC 133 |
| `npcs/Student2_Right3.png` | 16×24 | NTUT, maze | NPC 103, NPC 133 |
| `npcs/Student2_Up.png` | 16×24 | NTUT, maze | NPC 103, NPC 133 |
| `npcs/Student2_Up2.png` | 16×24 | NTUT, maze | NPC 103, NPC 133 |
| `npcs/Student2_Up3.png` | 16×24 | NTUT, maze | NPC 103, NPC 133 |
| `npcs/Student3_Down.png` | 16×24 | ExamOffice | NPC 142 |
| `npcs/Student3_Left.png` | 16×24 | ExamOffice | NPC 142 |
| `npcs/Student3_Right.png` | 16×24 | ExamOffice | NPC 142 |
| `npcs/Student3_Up.png` | 16×24 | ExamOffice | NPC 142 |
| `npcs/TA0_Down.png` | 16×24 | Class12F, ElevatorD, TechBuilding, maze | NPC 101, NPC 113 |
| `npcs/TA0_Left.png` | 16×24 | Class12F, ElevatorD, TechBuilding, maze | NPC 101, NPC 113 |
| `npcs/TA0_Right.png` | 16×24 | Class12F, ElevatorD, TechBuilding, maze | NPC 101, NPC 113 |
| `npcs/TA0_Up.png` | 16×24 | Class12F, ElevatorD, TechBuilding, maze | NPC 101, NPC 113 |
| `npcs/TA2_Down.png` | 16×24 | Class12F | NPC 111 |
| `npcs/TA2_Left.png` | 16×24 | Class12F | NPC 111 |
| `npcs/TA2_Right.png` | 16×24 | Class12F | NPC 111 |
| `npcs/TA2_Up.png` | 16×24 | Class12F | NPC 111 |
| `npcs/TreeObstical_Down.png` | 16×16 | FirstRoute, level | NPC 138, NPC 139 |

### Ground tiles (30)

| File | Size (px) | Used on | Note |
| --- | --- | --- | --- |
| `tiles/CalmWater.png` | 16×16 | NTUT |  |
| `tiles/caroad.png` | 16×16 | NTUT |  |
| `tiles/church_inside.png` | 176×240 | church |  |
| `tiles/ClassTile.png` | 16×16 | Class12F, HallWay12 |  |
| `tiles/Concrete.png` | 16×16 | NTUT, TechBuilding, maze |  |
| `tiles/deck.png` | 16×16 | level, wood |  |
| `tiles/Dirt1.png` | 16×16 | NTUT, level, maze |  |
| `tiles/edge.png` | 16×16 | NTUT |  |
| `tiles/ElevatorTile.png` | 16×16 | Class12F, ElevatorD, ElevatorU, HallWay12, TechBuilding, woodB1 |  |
| `tiles/Grass1.png` | 16×16 | FirstRoute, GENERATED_CAVE, NTUT, StartTown, exampleMap, level, maze, side1 |  |
| `tiles/Gravel.png` | 16×16 | TechBuilding |  |
| `tiles/GreyBrick.png` | 16×16 | NTUT |  |
| `tiles/HouseFloor.png` | 16×16 | ExamOffice, PlayerHouse, PlayerHouse2F |  |
| `tiles/OakLabFloor.png` **(Pokémon-specific: replace first)** | 16×16 | StartLab |  |
| `tiles/PCFloorTile.png` | 16×16 | church, inside |  |
| `tiles/PCWall1.png` | 16×32 | inside |  |
| `tiles/PokeMartTile.png` **(Pokémon-specific: replace first)** | 16×16 | PokeMart |  |
| `tiles/RedBrick.png` | 16×16 | NTUT |  |
| `tiles/Road.png` | 16×16 | side1 |  |
| `tiles/sand.png` | 16×16 | StartTown, level |  |
| `tiles/sand1.png` | 16×16 | — |  |
| `tiles/sand2.png` | 16×16 | — |  |
| `tiles/wallstone1.png` | 16×16 | NTUT |  |
| `tiles/wallstone2.png` | 16×16 | NTUT |  |
| `tiles/wallstone3.png` | 16×16 | NTUT |  |
| `tiles/wallstone4.png` | 16×16 | NTUT |  |
| `tiles/wallstone5.png` | 16×16 | NTUT |  |
| `tiles/wallstone6.png` | 16×16 | — |  |
| `tiles/wallstone7.png` | 16×16 | — |  |
| `tiles/wallstone8.png` | 16×16 | NTUT |  |

### Props (116)

| File | Size (px) | Used on | Note |
| --- | --- | --- | --- |
| `props/bike1.png` | 16×32 | NTUT |  |
| `props/bike2.png` | 16×32 | NTUT |  |
| `props/Boat.png` | 64×40 | StartTown, level |  |
| `props/BookShelf.png` | 31×29 | PlayerHouse, PlayerHouse2F |  |
| `props/Building2.png` | 112×120 | — | PROP_NTUT_BUILDING2 |
| `props/Building4.png` | 128×109 | NTUT | PROP_NTUT_BUILDING4 |
| `props/Building5.png` | 64×56 | NTUT | PROP_NTUT_BUILDING5, GEN_BUILDING1 |
| `props/Building6.png` | 80×96 | — | PROP_NTUT_BUILDING6 |
| `props/CafeteriaBuilding.png` | 119×179 | NTUT | PROP_NTUT_CAFETERIA_BUILDING |
| `props/car1.png` | 48×64 | NTUT |  |
| `props/Checkpoint2.png` | 80×80 | level | PROP_CHECKPOINT |
| `props/Checkpoint3.png` | 96×80 | NTUT, level | PROP_CHECKPOINT2 |
| `props/Checkpoint4.png` | 80×76 | StartTown |  |
| `props/Checkpoint5.png` | 80×76 | FirstRoute |  |
| `props/Church.png` | 110×166 | level | PROP_CHURCH |
| `props/city_build.png` | 80×79 | — | CITY_BUILD1 |
| `props/ClassComputer.png` | 16×27 | Class12F, ExamOffice |  |
| `props/ClassTable.png` | 64×28 | Class12F, ExamOffice |  |
| `props/ClassWall.png` | 32×30 | Class12F |  |
| `props/column.png` | 132×150 | NTUT |  |
| `props/Computer.png` | 16×22 | Class12F, ExamOffice |  |
| `props/ComputerChairBack.png` | 20×24 | Class12F, ExamOffice |  |
| `props/ComputerChairFront.png` | 20×20 | Class12F, ExamOffice |  |
| `props/crosswalk.png` | 16×16 | NTUT |  |
| `props/crosswalk1.png` | 16×16 | NTUT |  |
| `props/deck_1.png` | 16×16 | level | WOODEN_DECK |
| `props/door0.png` | 16×16 | level | DOOR_OPENING_GYM, DOOR_OPENING_PC, DOOR_OPENING_PM |
| `props/door1.png` | 16×16 | level | DOOR_OPENING_GYM, DOOR_OPENING_PC, DOOR_OPENING_PM |
| `props/door2.png` | 16×16 | level | DOOR_OPENING_GYM, DOOR_OPENING_PC, DOOR_OPENING_PM |
| `props/door3.png` | 16×16 | level | DOOR_OPENING_GYM, DOOR_OPENING_PC, DOOR_OPENING_PM |
| `props/ElevatorDoorRtoL.png` | 9×54 | HallWay12, TechBuilding | PROP_ELEVATORDOOR_R_TO_L |
| `props/ElevatorWall1.png` | 80×40 | ElevatorD, ElevatorU | PROP_ELEVATOR_WALL |
| `props/ElevatorWall2.png` | 80×40 | ElevatorD, ElevatorU | PROP_ELEVATOR_WALL |
| `props/ElevatorWall3.png` | 80×40 | ElevatorD, ElevatorU | PROP_ELEVATOR_WALL |
| `props/FilingCabinet.png` | 16×32 | ExamOffice, inside | PROP_PC |
| `props/Flower1.png` | 16×16 | NTUT | PROP_FLOWER |
| `props/Flower2.png` | 16×16 | NTUT | PROP_FLOWER |
| `props/Flower3.png` | 16×16 | NTUT | PROP_FLOWER |
| `props/Flower4.png` | 16×16 | NTUT | PROP_FLOWER |
| `props/Flower5.png` | 16×16 | NTUT | PROP_FLOWER |
| `props/GateBotEnd.png` | 16×16 | NTUT, TechBuilding | PROP_GATE_END |
| `props/GateBotEnd2.png` | 16×16 | NTUT, TechBuilding | PROP_GATE_END2 |
| `props/GateMiddle.png` | 16×16 | NTUT, TechBuilding | PROP_GATE_MIDDLE |
| `props/GateMiddle2.png` | 16×16 | NTUT, TechBuilding | PROP_GATE_MIDDLE2 |
| `props/GateMiddle3.png` | 27×16 | NTUT, TechBuilding | PROP_GATE_MIDDLE3 |
| `props/GateTopEnd.png` | 16×16 | NTUT, TechBuilding | PROP_GATE_TOP |
| `props/GateTopEnd2.png` | 16×16 | NTUT, TechBuilding | PROP_GATE_TOP2 |
| `props/HallWayDoor.png` | 64×24 | HallWay12 | PROP_HALLWAY_DOOR |
| `props/HallWayWall.png` | 64×24 | ExamOffice, HallWay12 | PROP_HALLWAY_WALL |
| `props/HouseStairCase.png` | 32×39 | PlayerHouse, woodB1 |  |
| `props/HouseStairCaseDown.png` | 32×38 | PlayerHouse2F, wood |  |
| `props/InDoorWall.png` | 16×27 | PlayerHouse, PlayerHouse2F, wood |  |
| `props/intro1.png` | 16×64 | — | PROP_INTRO |
| `props/intro2.png` | 16×64 | — | PROP_INTRO |
| `props/intro3.png` | 16×64 | — | PROP_INTRO |
| `props/intro4.png` | 16×64 | — | PROP_INTRO |
| `props/intro5.png` | 16×64 | — | PROP_INTRO |
| `props/introsky1.png` | 16×64 | HallWay12 | PROP_INTRO |
| `props/introsky2.png` | 16×64 | HallWay12 | PROP_INTRO |
| `props/introsky3.png` | 16×64 | HallWay12 | PROP_INTRO |
| `props/introsky4.png` | 16×64 | HallWay12 | PROP_INTRO |
| `props/introsky5.png` | 16×64 | HallWay12 | PROP_INTRO |
| `props/LabTable.png` | 48×26 | ExamOffice, StartLab |  |
| `props/LampPost.png` | 16×39 | NTUT | PROP_LAMP_POST |
| `props/market1.png` | 50×50 | — |  |
| `props/market2.png` | 50×50 | woodB1 |  |
| `props/market3.png` | 50×50 | — |  |
| `props/market4.png` | 50×50 | level |  |
| `props/NTUT_Ball.png` **(Pokémon-specific: replace first)** | 27×33 | NTUT | PROP_NTUT_BALL_STATUE |
| `props/ntut_build_1.png` | 127×79 | NTUT | PROP_NTUT_MOSS_BUILDING |
| `props/ntut_build_2.png` | 198×132 | NTUT | PROP_NTUT_BUILDING7 |
| `props/ntut_build_3.png` | 59×158 | NTUT | PROP_NTUT_BUILDING8 |
| `props/ntut_build_4.png` | 146×142 | NTUT | PROP_NTUT_BUILDING9 |
| `props/ntut_build_5.png` | 191×111 | NTUT | PROP_NTUT_BUILDING3 |
| `props/ntut_build_6.png` | 191×111 | NTUT | PROP_NTUT_BUILDING1 |
| `props/NTUT_Building1.png` | 80×96 | — | GEN_BUILDING2 |
| `props/NTUT_Building1Moss.png` | 80×96 | — | MOSS_GENWORLDBUILDING |
| `props/ntutbuild10.png` | 83×167 | NTUT |  |
| `props/ntutbuild11.png` | 179×144 | NTUT |  |
| `props/PalmTree.png` | 44×57 | NTUT, side1 | PROP_PALM_TREE |
| `props/ParkTable.png` | 48×41 | NTUT, TechBuilding | WOODEN_TABLE |
| `props/PC_doormat.png` | 28×12 | ExamOffice, PlayerHouse, PokeMart, StartLab, inside, maze, wood | PROP_DOORMAT |
| `props/PCDesk1.png` | 112×64 | inside | PROP_PC_DESK |
| `props/PCWall2.png` | 16×64 | inside | PROP_PC_WALL_LEFT |
| `props/PCWall3.png` | 16×64 | inside | PROP_PC_WALL_RIGHT |
| `props/PlayerHouse.png` | 80×72 | StartTown |  |
| `props/PokeCentre.png` **(Pokémon-specific: replace first)** | 80×70 | level | PROP_POKECENTER |
| `props/PokeMart.png` **(Pokémon-specific: replace first)** | 64×62 | level | POKEMART (Placeholder ID) |
| `props/PokeMartDesk.png` **(Pokémon-specific: replace first)** | 64×56 | PokeMart | PROP_PM_DESK |
| `props/PokeMartSign1.png` **(Pokémon-specific: replace first)** | 68×62 | level | POKEMART_SIGN (Placeholder ID) |
| `props/PokeMartSign2.png` **(Pokémon-specific: replace first)** | 68×62 | level | POKEMART_SIGN (Placeholder ID) |
| `props/PokeMartSign3.png` **(Pokémon-specific: replace first)** | 68×62 | level | POKEMART_SIGN (Placeholder ID) |
| `props/PokeMartSign4.png` **(Pokémon-specific: replace first)** | 68×62 | level | POKEMART_SIGN (Placeholder ID) |
| `props/PokemonGym.png` **(Pokémon-specific: replace first)** | 113×85 | level | PROP_POKEMONGYM |
| `props/SmallTree.png` | 16×24 | NTUT | PROP_SMALL_TREE |
| `props/stair_left.png` | 16×16 | side1 | STAIRS_LEFT1 |
| `props/Stairs_North.png` | 32×64 | TechBuilding | PROP_STAIRS_NORTH |
| `props/StartTownLab.png` | 112×72 | StartTown |  |
| `props/TallGrass2.png` | 16×16 | NTUT, StartTown, level | PROP_TALLGRASS |
| `props/TallGrass3.png` | 16×16 | NTUT, StartTown, level | PROP_TALLGRASS |
| `props/TallGrass4.png` | 16×16 | NTUT, StartTown, level | PROP_TALLGRASS |
| `props/TallTree.png` | 48×79 | NTUT | PROP_TALL_TREE |
| `props/TechBuilding.png` | 160×195 | NTUT | PROP_NTUT_TECH_BUILDING |
| `props/TechBuilding12.png` | 144×304 | NTUT | PROP_NTUT_TECH_BUILDING2 |
| `props/Tree.png` | 32×48 | FirstRoute, NTUT, StartTown, exampleMap, level, maze | PROP_TREE |
| `props/Truck.png` | 47×34 | NTUT, level | PROP_TRUCK1 |
| `props/UmbrellaStand.png` | 48×48 | NTUT | PROP_UMBRELLA_STAND |
| `props/wallstone_1.png` | 16×16 | — | PROP_LOG_LEFT2 |
| `props/wallstone_2.png` | 16×16 | — | PROP_LOG_LEFT1 |
| `props/wallstone_3.png` | 16×16 | NTUT | PROP_LOG_DOWN2 |
| `props/wallstone_4.png` | 16×16 | NTUT | PROP_LOG_DOWN3 |
| `props/wallstone_5.png` | 16×16 | — | PROP_LOG_DOWN1 |
| `props/wallstone_6.png` | 16×16 | NTUT | PROP_LOG_up2 |
| `props/wallstone_7.png` | 16×16 | — | PROP_LOG_up1 |
| `props/WhitePillar.png` | 37×51 | NTUT | PROP_WHITE_PILLAR |
| `props/wood_house.png` | 69×71 | level | WOODEN_HOUSE (Placeholder ID) |

### Items (2)

| File | Size (px) | Used on | Note |
| --- | --- | --- | --- |
| `items/Axe_Item.png` | 16×16 | FirstRoute | Axe_Item |
| `items/StudentCard.png` | 60×45 | — | StudentCard |

### Screens (UI) (7)

| File | Size (px) | Used on | Note |
| --- | --- | --- | --- |
| `UI/BWTextBox3.png` | 1280×144 | — |  |
| `UI/Cursor.png` | 8×11 | — |  |
| `UI/itemstorage_bg.png` | 1280×720 | — |  |
| `UI/MenuBoxUI.png` | 480×560 | — |  |
| `UI/MenuBoxUI2.png` | 617×720 | — |  |
| `UI/panel_rect.png` | 256×98 | — |  |
| `UI/TitleScreen.png` | 1280×720 | — |  |
