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
| 4.7 | Map preview: maps drawn to PNG from VS Code, an id palette, a map viewer window |
| 4.8 | Map parity: the preview checked against the running game |
| 5 | Dialogue trees with choices |
| 6 | Clues, the Notebook screen, presenting clues in dialogue |
| 7 | The case, the accusation and its endings |
| 8 | Maps made in the Tiled editor |
| 9 | The first case: 3 locations, 4–5 characters, about 6 clues |
| 10 | Split engine and game |

The engine grows with the game: each system is built because the first case needs it, and kept free of detective-specific code so another game could reuse it. The first milestone is one complete case that can be played start to finish.

## Controls

| Key | Action |
| --- | --- |
| Arrow keys | Move |
| `Z` | Interact / confirm |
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

Play scripts (`tests/play/*.play`) drive the real game with scripted key presses and check its state, so screens and input can be tested without a person at the keyboard. Each `dump` writes the game state as JSON and a screenshot; the commands are listed in [`include/PlayScript.hpp`](include/PlayScript.hpp). A scripted run uses its own save folder and never touches your saves.

Release build that runs from any folder:

```sh
cmake -DCMAKE_BUILD_TYPE=Release -B build-release
cmake --build build-release -j4
cmake --install build-release --component game --prefix dist/RPGEngine
cd build-release && cpack      # optional: RPGEngine-<version>-<OS>.zip
```

`dist/RPGEngine/` then holds the executable, `Resources/` and PTSD's shaders.

Saves (`save_slot_N.json`) and `settings.json` are stored per user: `%APPDATA%\RPGEngine` on Windows, `~/.local/share/RPGEngine` on Linux. Set `RPGENGINE_USER_DIR` to use another folder, and `RPGENGINE_RESOURCE_DIR` to load `Resources/` from elsewhere. Saves from PokemonLikeEngine (`%APPDATA%\PokemonRIPOFF`) aren't carried over.

## Project layout

```text
├── PTSD/                 Framework: rendering, input, audio (vendored, locally modified)
├── include/, src/        Game code, one .hpp/.cpp pair per class
│   ├── App*              Top-level state machine; dialogue in AppDialogue.cpp
│   ├── Map, NPC, Player  Overworld: CSV maps, warps, NPC movement and dialogue
│   ├── GameContext       Game state for rules: flags, items, money, game modules (saved per module)
│   ├── Rules, NpcRules   Conditions, effects and events in JSON (give item, shop, warp, …), testable without a window
│   ├── Triggers, Casebook   triggers.json ("on this event, if …, then …"); the clue list
│   ├── ContentTools      --check, --schema, --story-report, --map-text, --map-image (see docs/CONTENT.md)
│   ├── SaveSystem        Save slots (JSON)
│   ├── GameInput, Playtest, PlayScript   Keyboard/frame-time access; scripted runs (--script)
│   └── ResourcePaths     Finds Resources/ and the per-user folder at runtime
├── Resources/
│   ├── data/             JSON game data: items, NPCs, triggers, props, tiles, music
│   ├── maps/             <Name>_ground.csv + <Name>_props.csv, connections.txt (warps)
│   └── UI/, npcs/, player/, tiles/, props/, audio/, …   assets
├── tests/                googletest suite, runs without a window (target RPGEngineTests)
│   └── play/             Play scripts for the running game
├── docs/                 DETECTIVE_PLAN.md: the roadmap; CONTENT.md: making NPCs, clues, triggers, maps; ART.md: replacing the art
├── CMakeLists.txt        Build, install and packaging
└── files.cmake           List of source, header and test files (add new files here)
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
