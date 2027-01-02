# RPGEngine

A top-down 2D RPG engine in **C++17**, built on the **PTSD (Practical Tools for Simple Design)** framework from NTUT's OOPL course, and a **detective game** made with it: explore, question people, collect clues, and accuse the culprit with evidence. No battles.

![The exam office: somebody has been through every drawer](ScreenShots/exam-office.png)

## Make your own game

**RPGEngine Studio** makes games like this one without programming. Start `RPGEngineStudio`:

1. **New game...** asks for a title and makes a game that already runs: two rooms, somebody to talk to, a letter to find. It opens in the editor.
2. **Edit** changes it with the mouse: draw the rooms, place people and things, write what they say. **Play** plays it.
3. **Export...** makes a folder with your game in it. Send a friend the whole folder: it runs without the Studio.

![RPGEngine Studio's first page: your games, with Edit, Play and Export](ScreenShots/studio.png)

There is no download yet: build it as below; the program is `build/games/data/RPGEngineStudio`. How to make the content is in [`docs/CONTENT.md`](docs/CONTENT.md).

**Members:** Abdulahad Aswat ([MrAAAswat](https://github.com/MrAAAswat)), G.Amarjargal Eddie ([UncleAmra](https://github.com/UncleAmra))

## The game: *The Finals*

Monday's exam is gone from a locked office at NTUT, and the folder it was in is still sealed. The Chief gives you a notebook and a student card. The rest is up to you.

- **Look and ask.** Talk to people and examine objects. What matters goes in your notebook.
- **Show what you found.** Some people only talk when they see a clue.
- **Accuse.** When you know who did it, go to the Chief in the hallway on the 12th floor: name a suspect and choose up to three clues. The right name without enough proof doesn't close the case, and the wrong one ends it, so save first.

![The notebook, with three clues](ScreenShots/notebook.png)

## Status

RPGEngine starts from [PokemonLikeEngine](https://github.com/MrAAAswat/PokemonLikeEngine), a Pokémon-style RPG, and keeps its engine: maps, warps, NPCs with flag-based dialogue, inventory, saves, packaging and a headless test suite. The Pokémon game (battles, catching, the party) has been removed; the last version with it is the tag `pokemon-final`. The case is played on the old maps, in black and white; many of the old sprites are still in use and are being replaced ([`docs/ART.md`](docs/ART.md)).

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
| 9 | The first case, *The Finals*, with a check that it can always be solved |
| 10 | Split engine and game, with a second, tiny game as proof |
| 11 | Editor safety: no silent edits of a build folder's copy, one map viewer per game |
| 12 | The TA's clue can be found whichever order the player meets people in |
| 13 | Measuring drawing: frame times, what each frame draws, and a picture-by-picture comparison of two runs |
| 14 | A story index: where every flag, clue and item is set and read, and a story report that gets it right |
| 15 | Editing data files without disturbing them, and undo for new props, tiles and warps |
| 16 | Every condition, effect and event says what its argument is, for the forms to come and for typed schemas |
| 17 | People in the map editor: a New person form, a copy of someone, an optional name, and what each NPC does at a glance |
| 18 | A form for conditions and effects: pick a kind from a list, fill in its argument, group, wrap and reorder, no JSON typed |
| 19 | Quest flags on people in the editor: a window for everything an NPC is and does, and the map shown at a moment of the story |
| 20 | Play from here: right-click a cell in the map viewer and play the game from there, at the story moment shown |
| 21 | A quicker map editor: an edit redraws only what it changed (NTUT from about 240 ms to 40 ms), checked against a whole redraw |
| 22 | The story's outline in `story.json`: quests and situations reached as the story moves on, which triggers can react to and `--check` can judge |
| 23 | The story view: the situations as blocks on a timeline, with what each waits for and where it is set and read, one click from VS Code |
| 24 | The studio: the map, the story, the palette, the inspector, problems and the history of changes as docked panels in one window |
| 25 | Story editing: situations, what each waits for and what happens when it is reached, new flags, and a flag renamed in every file, all without JSON and undoable |
| 26 | Palette and selection: people, props, items and tiles in tabs by name, dragged onto the map; a rectangle of things moved, copied or deleted as one step; a key for every tool; problems marked on the map; a first-run guide |
| 27 | The story played in every order that matters: `--check` warns about a clue, flag or item that one order of play misses for good, with the steps that miss it |
| 28 | Play this situation: the game plays itself from a new game to any situation of the story, then hands over the keyboard; the same scripts, with checks, run in CI for every situation |
| 29 | Zones in the map editor: drag out an area the story can react to, resize or move it by its edges, rename it (its triggers follow) or delete it; moving a prop a trigger names by its cell warns |
| 30 | Faster drawing in PTSD: GL questions asked once instead of every draw, debug output only on request, the renderer draws only what is visible, and sprites of equal depth in a fixed order |
| 31 | Faster map loads: a map is cleared in one pass (a 40,000-tile map in a fraction of a second instead of 17 s), props share their pictures, water is made once |
| 32 | People and things on the ground are drawn only near the screen, as tiles and props already were: a crowd of 1,000 NPCs costs half the time a frame |
| 33 | Walk cycles and water keep time with the game, not the wall clock: a scripted run draws the same frames every time, water no longer runs fast on fast screens, and NPCs drawn alike share their pictures (1,000 load in 0.15 s, not 2.5) |
| 34 | For people who never open a file: drop any pictures on the studio to make a person's look (the facing and steps guessed from the file names), and a simple mode that hides ids and file paths and says every problem in plain words |
| 35 | The dialogue canvas: a conversation as boxes and arrows in the story view; rename a node (every arrow follows), change what it says, its choices and what showing a clue leads to, add and remove nodes, all without JSON and undoable |
| 36 | The map drawn in batches: its pictures packed onto a few big textures and drawn in one call instead of one per sprite (NTUT: 1 call, not 496; a frame about a quarter of the time), every picture the same to the pixel |
| 37 | The ground uploaded once when a map loads and drawn from that buffer, only its rows near the screen (a 200x200 map: a frame in 0.7 ms instead of 7 to 9), every picture the same to the pixel |
| 38 | The game moves in fixed 1/60 s steps on any screen (60, 120, 144 Hz) with vsync, and no key press is lost or used twice; the window can be resized or made fullscreen (F11, or Settings), the picture scaled to fill it or in sharp whole steps; `--window 1920x1080` for testing, with the same dumps |
| 39 | A developer overlay over the running game (F1 in a Debug build, or `--overlay`): frame times, what was drawn, the flags, items and modules, and the last events; drawn after the play script's checks, so never in a dump |
| 40 | The overlay's Story pane: the situations reached, what the next ones still need in words, and a button that puts the game in any situation, as the story search plays there |
| 41 | Lights and particles: a map can be dark with lamps that light it (and flicker), smoke or dust drifting, all from the data files; the map editor shows the light as the game does; the gang's cellar is the first lit map |
| 42 | Tools that tell the truth: `--check` names every wrong value instead of stopping, finds what can't be walked to, and says so when it didn't check everything; a play script fails when the game logs an error; the editor keeps typed lines and refuses a rename that a broken entry would miss |
| 43 | The game behaves: the world waits while a menu or a conversation is open; people don't see through walls, and always reach you or speak up; a warp changes the music; a shop can always be closed, and buying something counts as getting it |
| 44 | RPGEngine Studio: a program for making games without programming, with a first page (New game, Open a folder, Edit, Play, Export), a starter game with its own pictures, and exported games that run by themselves |
| 45 | Endings, and choices the game remembers: the Studio's forms write an ending's pages, say what leads to it and show the page; a tick makes an answer one that people, pages and endings can ask about later; a person's first conversation in one click; plain words for the steps these need |

Phases 0 to 10 are merged, and the case can be played from start to finish. Phases 11 and up follow the plan for a friendlier editor, a story graph and faster drawing (`docs/DETECTIVE_PLAN.md`). Next: play-testing by people, and original art for the old sprites, tiles and audio before any public release.

The engine grows with the game: each system is built because the case needs it, and kept free of detective-specific code so another game can use it.

## Controls

| Key | Action |
| --- | --- |
| Arrow keys or `W` `A` `S` `D` | Move |
| `Shift` | Run (hold while moving) |
| `Z` | Interact / confirm, next line, pick a choice |
| Up, Down | Move the cursor in menus and choices |
| `X` | Close, go back |
| `I` | Open the start menu while walking: notebook, bag, save, settings |
| `F` | Quick save, while walking |
| `F11` | Fullscreen on and off (also in Settings, with vsync and how the picture fills the window) |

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

Play scripts (`tests/play/*.play`) drive the real game with scripted key presses and check its state, so screens and input can be tested without a person at the keyboard. Each `dump` writes the game state as JSON and a screenshot; the commands are listed in [`engine/include/PlayScript.hpp`](engine/include/PlayScript.hpp). A scripted run uses its own save folder and never touches your saves.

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
- **EDIT** lets you make a new map, add your own pictures as props and tiles, paint the ground with tiles (past the edge makes the map bigger), pick a person, prop, item or tile from the palette's tabs (by name) and click or drag it onto the map, drag one to move it, drag invisible walls, join maps with warps, delete and undo. Every click is saved in the CSV.
- **Select many**: drag over the floor to select everything in a rectangle, then drag one of them (or press the arrow keys) to move them all, Delete to remove them, Ctrl+C and Ctrl+V to copy them, even into another map. Each is one undo step. Every tool has a key (S, P, G, W, D); *Help → Keys* lists them, and a guide shows the basics the first time.
- **Problems** lists mistakes such as unknown ids and broken warps; click one to go to its cell. The cells they are about are marked on the map (red errors, yellow warnings). **screen** outlines what the player sees.
- The **Story** tab shows the story's situations as blocks on a timeline. Its **EDIT** changes them: a situation's title, what it comes after, when it is reached and what happens then; new situations and flags; a flag renamed in every file that names it. Each change is saved at once and can be undone.

The same tools on the command line:

```sh
./build/RPGEngine --map-view ExamOffice    # the studio: the map, the story and their panels
./build/RPGEngine --map-view ExamOffice --edit   # ready to place props
./build/RPGEngine --story-view --edit      # the story alone, ready to change
./build/RPGEngine --map-image ExamOffice   # mapview/ExamOffice.png (or: all)
./build/RPGEngine --map-palette            # mapview/palette.png: every id at its real size, and the free ids
./build/RPGEngine --check                  # checks all maps, dialogue, items and triggers (exit code 1: problems, 3: not everything checked)
```

[`docs/CONTENT.md`](docs/CONTENT.md) has the recipes: a new room, doors between maps, invisible walls, things to examine, NPCs and clues.

## A game without C++: *Exit Zero*

![A boy in a yellow cap, waiting under the cat clock in the mall](ScreenShots/exit-zero.png)

Your sister is waiting at Exit 0. The map of Sanchuan Main goes from 1 to 43. Eight maps of one maze of a station, a hall, a mall, three platforms and the passages between them, and three missions in any order: a sign painter's lost arrows, a boy waiting under the wrong clock, and a musician with somebody else's case. How you finish each one decides who is there at the end, and what becomes of them.

```bash
./build/games/data/RPGEngineStudio --game games/exit_zero
```

It is only JSON, CSV, pictures and music. The pictures are drawn by scripts with [Pixelbolt](https://github.com/skulitom/Pixelbolt); [`games/exit_zero/README.md`](games/exit_zero/README.md) has the maps, the missions and how to change them.

## Another game: *Lost Property*

![The waiting room: the old man has been given an afternoon, and it shows](ScreenShots/lost-property.png)

It's night at the last station on the line, and you are the new clerk of the lost property office. Five things have been handed in: a shadow, an afternoon, an apology, a laugh and a name. Four people are waiting. Anybody can be given anything, everybody takes it differently, and you can ask for it back. What is left over is yours, and decides the ending.

The world is blue and gray; the lost things are the only colour in it, and whoever gets one wears it. All of its pictures and its music are made by one script ([`games/lost_property/tools/draw_art.py`](games/lost_property/tools/draw_art.py)).

```sh
./build/games/lost_property/LostProperty
```

## Making another game

`games/sample/` is the smallest game on this engine: two rooms, one conversation and a lost axe. It has no code of its own: `Resources/data/game.json` gives its title and where it starts, and the rest is JSON and CSV files. RPGEngine Studio plays it:

```sh
./build/games/data/RPGEngineStudio --game games/sample
```

To start your own, copy that folder and follow "A new game" in [`docs/CONTENT.md`](docs/CONTENT.md).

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
│   ├── EditorShell, EditorContext, StoryPanel   The studio: that window's docked panels, and the story view as one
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
├── games/lost_property/  Lost Property: its rule, two screens, and all of its own data, maps, art and music
├── games/exit_zero/      Exit Zero: a whole game without C++, with its own art, music and play scripts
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
