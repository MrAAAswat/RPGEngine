# RPGEngine

A top-down 2D RPG engine in **C++17**, built on the **PTSD (Practical Tools for Simple Design)** framework from NTUT's OOPL course, being turned into a **detective game**: explore a few locations, question people, collect clues, and accuse the culprit with evidence. No battles.

**Members:** Abdulahad Aswat ([MrAAAswat](https://github.com/MrAAAswat)), G.Amarjargal Eddie ([UncleAmra](https://github.com/UncleAmra))

## Status

RPGEngine starts from [PokemonLikeEngine](https://github.com/MrAAAswat/PokemonLikeEngine), a Pokémon-style RPG, and keeps its engine: maps, warps, NPCs with flag-based dialogue, inventory, saves, packaging and a headless test suite. The Pokémon game (battles, catching, the party) has been removed; the last version with it is the tag `pokemon-final`. Until the first case is written, the old maps and characters remain as a walkable test world.

The roadmap is in [`docs/DETECTIVE_PLAN.md`](docs/DETECTIVE_PLAN.md):

| Phase | What |
| --- | --- |
| 0 | Housekeeping: rename to RPGEngine, rewrite the docs |
| 1 | Foundation: `GameContext`, action registry, versioned saves, Windows CI |
| 2 | Remove the Pokémon game |
| 3 | Scripted play-testing: play scripts, state dumps and screenshots |
| 4 | Conditions, effects and event triggers in JSON; a clue list (`Casebook`) |
| 4.5 | Stabilise: crash and bounds fixes, safe saves, play scripts in CI |
| 4.6 | Noir look (a black-and-white colour grade), replacement art, content tools |
| 4.7 | Map preview: a live map viewer opened from VS Code, maps drawn to PNG, an id palette, map checks |
| 4.8 | Map parity: the preview checked against the running game |
| 4.9 | Map editor: new maps, ground tiles, props and walls with the mouse in the map viewer; forms for new props and tiles |
| 5 | Dialogue trees with choices |
| 6 | Clues, the Notebook screen, presenting clues in dialogue |
| 7 | The case, the accusation and its endings |
| 8 | Areas of a map that react when the player walks in |
| 9 | The first case: 3 locations, 4–5 characters, about 6 clues |
| 10 | Split engine and game |

All ten phases are done. The first case, *The Finals*, can be played from start to finish.

The engine grows with the game: each system is built because the first case needs it, and kept free of detective-specific code so another game could reuse it. The first milestone is one complete case that can be played start to finish.

## Controls

| Key | Action |
| --- | --- |
| Arrow keys | Move |
| `Z` | Interact / confirm, next line, pick a choice |
| Up, Down | Move the cursor in menus and choices |
| `I` | Open the start menu (overworld only) |

## Building

The PTSD framework is in the repository (`PTSD/`, locally modified). The first configure downloads SDL2, GLEW, glm, spdlog, googletest, imgui and nlohmann/json, so it needs network access to GitHub. On Linux, install the OpenGL headers first (`libgl1-mesa-dev libglu1-mesa-dev`).

```sh
git clone https://github.com/MrAAAswat/RPGEngine.git
cd RPGEngine
cmake -DCMAKE_BUILD_TYPE=Debug -B build
cmake --build build -j4
./build/RPGEngine
ctest --test-dir build/tests --output-on-failure   # headless game-logic tests
./build/RPGEngine --script tests/play/new_game.play  # scripted run: PASSED/FAILED, dumps in playtest/
```

Play scripts (`tests/play/*.play`) drive the real game with scripted key presses and check its state, so screens and input can be tested without a person at the keyboard. Each `dump` writes the game state as JSON and a screenshot; the commands are listed in [`engine/include/PlayScript.hpp`](include/PlayScript.hpp). A scripted run uses its own save folder and never touches your saves.

Release build that runs from any folder:

```sh
cmake -DCMAKE_BUILD_TYPE=Release -B build-release
cmake --build build-release -j4
cmake --install build-release --component game --prefix dist/RPGEngine
cd build-release && cpack      # optional: RPGEngine-<version>-<OS>.zip
```

`dist/RPGEngine/` then holds the executable, `Resources/` and PTSD's shaders.

Saves (`save_slot_N.json`) and `settings.json` are stored per user: `%APPDATA%\RPGEngine` on Windows, `~/.local/share/RPGEngine` on Linux. Set `RPGENGINE_USER_DIR` to use another folder, and `RPGENGINE_RESOURCE_DIR` to load `Resources/` from elsewhere. Saves from PokemonLikeEngine (`%APPDATA%\PokemonRIPOFF`) aren't carried over.

## Making maps

Maps are CSV files edited in VS Code, and you can see them without starting the game:

![The map viewer showing the exam office: a table is selected, with the cells it covers outlined](ScreenShots/map-viewer.png)

1. Build the game, open this folder in VS Code and install the extensions it recommends.
2. Open a map, such as `Resources/maps/ExamOffice_props.csv`, and click **Map viewer** in the status bar (or *Terminal → Run Task… → `map: open viewer`*).
3. Edit the CSV and save: the window redraws in about a second.

- **Point at a cell** to see what is there and everything a big prop covers; green cells can still be walked on. Click to keep the outline while you type.
- **Red** cells are blocked, **cyan** cells hold an NPC, a blue **D** is a door, and a green ring is where the player arrives.
- **EDIT** lets you make a new map, add your own pictures as props and tiles, paint the ground with tiles (past the edge makes the map bigger), pick a prop from a list and click to place it, drag invisible walls, join maps with warps, delete and undo. Every click is saved in the CSV.
- **Problems** lists mistakes such as unknown ids and broken warps; click one to go to its cell. **screen** outlines what the player sees.

The same tools on the command line:

```sh
./build/RPGEngine --map-view ExamOffice    # the viewer window
./build/RPGEngine --map-view ExamOffice --edit   # ready to place props
./build/RPGEngine --map-image ExamOffice   # mapview/ExamOffice.png (or: all)
./build/RPGEngine --map-palette            # mapview/palette.png: every id at its real size, and the free ids
./build/RPGEngine --check                  # checks all maps, dialogue, items and triggers
```

[`docs/CONTENT.md`](docs/CONTENT.md) has the recipes: a new room, doors between maps, invisible walls, things to examine, NPCs and clues.

## Project layout

```text
├── PTSD/                 Framework: rendering, input, audio (vendored, locally modified)
├── engine/               The engine, one .hpp/.cpp pair per class; names no game
│   ├── App*              Top-level state machine; dialogue in AppDialogue.cpp
│   ├── Map, NPC, Player  Overworld: CSV maps, warps, NPC movement and dialogue
│   ├── GameContext       Game state for rules: flags, items, money, game modules (saved per module)
│   ├── Rules, NpcRules   Conditions, effects and events in JSON (give item, shop, warp, …), testable without a window
│   ├── Dialogue, DialogueScreen   dialogues.json: conversations with choices; the dialogue box
│   ├── GameDefinition    What a game adds to the engine; DetectiveGame is this one
│   ├── Zones             Named areas of a map that raise an event when entered
│   ├── StoryReach        What a player can ever get to; used to check the case can be solved
│   ├── UiWidgets         Pictures, wrapped text and lists that screens are made of
│   ├── Triggers          triggers.json ("on this event, if …, then …")
│   ├── ContentTools      --check, --schema, --story-report, --map-text, --map-image (see docs/CONTENT.md)
│   ├── MapViewer, MapPreview, MapChecks   The map viewer window, how maps are drawn without the game, map checks
│   ├── MapEditor, MapDocument, MapEditPanel   Editing maps in that window, saved in the CSVs
│   ├── NewMap, AssetRegistry, MapForms   New maps, and new props and tiles in the JSON files
│   ├── SaveSystem        Save slots (JSON)
│   ├── GameInput, Playtest, PlayScript   Keyboard/frame-time access; scripted runs (--script)
│   └── ResourcePaths     Finds Resources/ and the per-user folder at runtime
├── games/detective/      This game: clues, notebook, case, accusation
│   ├── DetectiveGame     What this game adds to the engine
│   ├── Casebook          The clues found so far, defined in clues.json
│   ├── NotebookScreen    The clues found so far (start menu)
│   ├── CaseFile          The case: suspects, proof, endings, and judging an accusation
│   └── AccusationScreen  Pick a suspect and the clues, read the verdict
├── games/sample/         The smallest game on the engine: start here for a new one
├── Resources/
│   ├── data/             JSON game data: items, NPCs, triggers, props, tiles, music
│   ├── maps/             <Name>_ground.csv + <Name>_props.csv, connections.txt (warps)
│   └── UI/, npcs/, player/, tiles/, props/, audio/, …   assets
├── tests/                googletest suite, runs without a window (target RPGEngineTests)
│   └── play/             Play scripts for the running game
├── docs/                 DETECTIVE_PLAN.md: the roadmap; CONTENT.md: making NPCs, clues, triggers, maps; ART.md: replacing the art
├── CMakeLists.txt        Build, install and packaging
└── engine/files.cmake    List of the engine's and the tests' files (add new files here)
```

Maps are two CSV layers: ground tiles, and props/NPCs placed by ID (`props.json`, `npcs.json`). What NPCs say and do is data, with conditions and effects:

```json
"dialogue": [{ "if": [{ "flag": "met_ta1" }], "lines": ["..."] }, { "lines": ["..."] }],
"then": [{ "if": [{ "not_flag": "met_ta1" }], "then": [{ "give_item": "StudentCard" }, { "set_flag": "met_ta1" }] }]
```

`triggers.json` runs effects on game events: `{ "id": "...", "on": "MapEntered", "map": "Study", "once": true, "then": [...] }`.

[`CLAUDE.md`](CLAUDE.md) has the full architecture notes and contribution rules.

## Built with

- **PTSD**: [practical-tools-for-simple-design](https://github.com/ntut-open-source-club/practical-tools-for-simple-design)
- **CMake**, **nlohmann/json**, **googletest**

## Credits

Started as the final project for OOPL 2026 at NTUT (PokemonLikeEngine).

| Member | Contribution to PokemonLikeEngine |
| --- | --- |
| Abdulahad Aswat | 60% |
| G.Amarjargal Eddie | 40% |
