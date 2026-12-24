# CLAUDE.md — RPGEngine

A top-down RPG engine in C++17 built on **PTSD** (Practical Tools for Simple Design, an SDL2 + OpenGL framework from NTUT's OOP course). Most game content is data-driven from `Resources/`.

**Where this repo is going:** RPGEngine is a copy of PokemonLikeEngine (same history up to `d023334`), being turned into a **detective game**: explore, question people, collect clues, accuse the culprit. No battles. The roadmap is **`docs/DETECTIVE_PLAN.md`** (phases 0–10); read it before starting any feature work. Its *Direction* section is binding: a **game-driven engine** — build only what the detective case needs, but as reusable engine pieces (engine code never names detective or Pokémon concepts; new code takes a `GameContext&`, not globals; content errors name file and field). ECS, chunking, culling, fixed timestep, and profiling are deliberately deferred; a small map editor is phase 4.9.

The Pokémon game was removed in phase 2; the git tag `pokemon-final` is its last version. What's left is the engine plus the old maps and NPCs as a test world, rewritten in phase 4.6 as a small noir prologue (a gang runs the town, the Chief hands you a case file, someone at NTUT steals exam papers); the sprites are still the old ones until the art is replaced. The executable is `RPGEngine`.

This file describes the repo as of phase 10, merged into `main` on 2026-12-21. If you change something listed here, update this file in the same commit.

### Working on the plan

- One phase = one branch (`phase<N>/<topic>`) = one pull request to `origin` (`MrAAAswat/RPGEngine`). `upstream` is the original PokemonLikeEngine; push is disabled there.
- Each phase ships headless tests for its logic, a `CLAUDE.md` update, and a play-test before merging.
- New game rules go in plain classes with no SDL/rendering that take a `GameContext&` (as the `Rules` conditions and effects do), so they can be tested headlessly; `App` only draws and reads input. Each phase also adds play scripts (`tests/play/`) for what it changes on screen.
- New content is data-first, and **`docs/CONTENT.md` is the how-to** (recipes plus the content tools `--check`, `--story-report`, `--map-text`, `--schema`): `Resources/data/*.json` (`triggers.json`, `dialogues.json`, `clues.json`, `case.json` and `story.json` exist; maps stay CSV, made with the map editor), checked by `DataConsistencyTest`.

---

## 1. Build and run

```bash
cmake -DCMAKE_BUILD_TYPE=Debug -B build
cmake --build build -j4
./build/RPGEngine
```

- **Release / packaging:** `cmake -DCMAKE_BUILD_TYPE=Release -B build-release`, build, then `cmake --install build-release --component game --prefix dist/RPGEngine` gives a folder that runs anywhere (`RPGEngine`, `Resources/`, `ptsd-assets/shaders/`); `cpack` in the build folder zips it. Only the `game` install component is packaged: bundled libraries register install rules of their own. On MinGW the game links its C++ runtime statically.
- **Paths are found at runtime** (`ResourcePaths`, see §3); nothing depends on where the source tree is, except the last-resort fallback used when running from a build folder.
- **First configure downloads dependencies** (SDL2, SDL2_image/ttf/mixer, GLEW, glm, spdlog, googletest, imgui, nlohmann/json) into `PTSD/lib/` and `build/_deps/`. It needs network access to GitHub. On Linux it also needs OpenGL headers (`libgl1-mesa-dev libglu1-mesa-dev`).
  - If `github.com/.../archive/refs/tags/...zip` downloads are blocked (some sandboxes), `git clone --depth 1 --branch <tag>` spdlog `v1.10.0`, googletest `v1.13.0` and imgui `v1.90.4-docking` into `PTSD/lib/<name>` and pass `-DFETCHCONTENT_SOURCE_DIR_SPDLOG=…` (and `_GOOGLETEST`, `_IMGUI`) pointing at them.
- **Use `-j4` or lower** on machines with little RAM; `-j16` has been seen to get `cc1plus` killed.
- Include paths and **asset file names are case-sensitive on Linux**: PTSD headers are under `Util/`, `Core/`, not `util/`, and a JSON reference to `LAMP.png` doesn't find `Lamp.png`. Windows hides these mistakes; `AssetNamesTest` compares names exactly, so it catches them on Windows too. To change only the case of a tracked file on Windows, use `git mv -f old New`.
- A clean build has 3 known warnings in game code (unused parameters in `MapGenerator.cpp`). Don't add more.
- The engine (`engine/`) is built once as the static library `RPGEngineCore`. A game is an object library (`games/detective`, `games/lost_property`, `games/sample`) that defines `MakeGame()`; `rpgengine_add_executable(NAME GAME)` makes its program from the engine's `main.cpp`. `RPGEngine` is the detective game, `build/games/sample/RPGEngineSample` the sample; the tests link the detective game.

### Verifying a change

```bash
cmake --build build -j4                         # builds the game and RPGEngineTests
ctest --test-dir build/tests --output-on-failure
```

1. The build must succeed with no new warnings.
2. All tests in `tests/` must pass. They run headlessly (no window) against the real `Resources/`: resource/user-folder paths, `GameContext` (flags, items, events, module save sections), every condition and effect kind through `Rules` with a recording `ActionScreen` (`RulesTest`, which also covers NPC rules, triggers and the `Casebook`), NPC lifetime, save round-trip, corrupt saves (kept as a copy), interrupted saves, save versions and migrations (including a Pokémon-era save), map layers (`MapGridTest`), settings without an audio device, exact-case asset names (in data files and in asset paths written in the code), and **data consistency** (`npcs.json` and `triggers.json` parse with the game's rules, so every kind, event, field and item name resolves, IDs are unique across props/NPCs/items, every map props layer uses known IDs, both layers of every map are the same rectangle). Add a test with each logic or data fix. New test files go in `TEST_FILES` in `engine/files.cmake`; tests call `InitDatabasesOnce()` from `tests/TestHelpers.hpp`, which also has `TestCharacter` (a player without sprites) and `RecordingScreen` (a fake `ActionScreen`).
3. GitHub Actions (`.github/workflows/ci.yml`) runs the same build and tests on Ubuntu 24.04 and on Windows (MSYS2 MinGW-w64) for every push and pull request. On Linux it also builds Debug with `-D_GLIBCXX_ASSERTIONS` (an out-of-range vector read stops the run), runs every play script under `xvfb-run` with `SDL_AUDIODRIVER=dummy` and software OpenGL, uploads `playtest/` as the `playtest-linux` artifact, on pull requests compares the dumps with the last green `main` run's in the job summary (for information; never fails), and checks the `cmake --install` layout. A `v*` tag builds Release and attaches the Linux zip to a GitHub release. Run the tests locally first anyway.
4. **Play scripts** check the running game: input, screens and their wiring. After a change to UI, maps, input or anything `App` does, run every script in `tests/play/`:
   ```bash
   for s in tests/play/*.play; do ./build/RPGEngine --script "$s" --hidden; done   # prints PASSED/FAILED per script
   ```
   A run opens the window (`--hidden` hides it as soon as PTSD creates it; it may flash), ignores the real keyboard, and writes `playtest/<script>/`: `report.txt` (every check), and `<name>.json` + `<name>.png` for each `dump` (read the PNGs to see the screen). A dump fails if the frame shows more than a few pixels of PTSD's pink missing-texture pattern (an image didn't load). Exit code 0 = passed, 1 = a check failed or the run stopped, 2 = the script has errors. Commands are documented in `engine/include/PlayScript.hpp` (`wait`, `press`, `hold`, `walk`, `wait_until`, `expect`, `dump`, `check_map`, `do EFFECTS` and its shorthands `flag`/`give`/`warp`, `quit`, and `play`, which ends the script and gives the running game to the player: real keyboard and clock, and its report written at that moment). Add a script for each new screen or interaction. Feel, timing and sound still need a person; say so in your summary.
5. **A change to how the game draws** keeps the pictures the same: copy `playtest/` aside before the change, run every script after it, and `RPGEngine --compare-dumps BEFORE playtest` must say `SAME` (`--max-pixels N` allows N differing pixels per dump, when a phase says so). `--perf` adds a `PERF frames= mean= p50= p95= max=` line (real milliseconds per frame) to a scripted run's report.txt; `render_counts.play` checks what the map draws (`render.*`). Times are only comparable on an otherwise idle machine. A change to the map editor's redraw: `RPGEngine --map-view NTUT --bench 20` times 20 edits and undos on a copy of the maps (in Debug the p95 must stay ≤ 100 ms) and must end with "the picture is the same as one drawn whole". **Until phase 33** a dump taken just after a walk can differ around the player between two runs of the same build (the walk animation's frame comes from the real clock, `Util::Animation`; `exam_office`'s `aisle`, `room_north`, `room_middle`, `room_south` and `hallway_after` do): before blaming a change, compare two runs of the old build.

---

## 2. Layout

```
engine/include, engine/src   The engine (one .hpp/.cpp pair per class, PascalCase); names no game
engine/files.cmake  Explicit list of the engine's and the tests' files — ADD NEW FILES HERE
games/detective/    The Finals: its modules and screens (own CMakeLists.txt with its file list); its content is Resources/
games/lost_property/ Lost Property: a second full game (one module, two screens, its own Resources/, art script, play script)
games/sample/       Two Rooms: the smallest game (one class, its own Resources/, a play script), proof that the engine stands alone
tests/              googletest tests (own CMakeLists.txt; target RPGEngineTests)
tests/play/         Play scripts (*.play) run with RPGEngine --script; output in playtest/ (ignored)
tools/              Helpers; not built (art_inventory.py → docs/ART.md, draw_sprites.py → replacement sprites, viewer_copy.cmake → the map viewer's copy of the exe)
CMakeLists.txt      Uses PTSD from ./PTSD (FETCHCONTENT_SOURCE_DIR_PTSD); writes build/compile_commands.json
.github/workflows/  CI: Linux Debug build + tests
.clang-format       Formatting for new and changed code
PTSD/               Vendored, locally modified framework. Don't edit unless the task is about PTSD.
Resources/
  data/             JSON game data (see §4)
  maps/             <Name>_ground.csv + <Name>_props.csv per map, connections.txt
  UI/, audio/, tiles/, props/, npcs/, player/, items/, ...  assets
  PotentialAssests/ Unused candidate assets
```

`engine/src/main.cpp` is added per game by `rpgengine_add_executable`, not in `files.cmake`. A new `.cpp` that isn't in `files.cmake` (or the game's `CMakeLists.txt`) is silently not compiled.

---

## 3. Architecture

Everything under `engine/` is for any game and names none (no clue, suspect or notebook: a word like that belongs in `games/detective/`, or comes in as data such as `Presentables::topic`). The Pokémon game was removed in phase 2 (tag `pokemon-final` has it). The maps, NPCs and items in `Resources/` are the old game's world with its Pokémon parts taken out; they are a test world until the first case replaces them (phase 9).

### App (`App.cpp` + `AppDialogue.cpp`) — top-level state machine

`App::State`: `START → TITLE → UPDATE` (overworld) and from there `DIALOGUE`, `START_MENU`, `INVENTORY_MENU`, `SHOP`, `SETTINGS`, `SCREEN`, `END`. `App::Update()` dispatches to one `Process<State>State()` per state.

- `App::Start()` copies saves/settings from older versions into the user folder (`ResourcePaths::MigrateLegacyUserFiles`), then loads `ItemDatabase`, settings and the title screen.
- `App::InitGameLoad(slot)` clears the flags, then loads a save slot (or starts a new game) — called for every game started from the title, which comes back after an ending.
- Overworld: `HandleOverworldInteraction` (NPCs, props, items on the ground), `HandleOverworldWarping` (doors).
- **NPC lifetime:** `Map` owns NPCs (`std::vector<std::shared_ptr<NPC>>`) and destroys them when a level loads. NPCs pass themselves on with `shared_from_this()` (`NPC` derives from `std::enable_shared_from_this`, so create them with `make_shared`). Anything that keeps an NPC beyond the current frame holds a `std::weak_ptr<NPC>`: `App::m_ActiveNPC` (open dialogue) and `Map::m_ApproachNPC` (an NPC walking up). Don't store raw `NPC*`.
- **Line of sight:** an NPC with `sight` in `npcs.json` that sees the player walks up (`Map::StartNPCApproach`) and starts its dialogue; its `flagOnInteract` is set so it doesn't do it again.
- **Dialogue** (`engine/include/Dialogue.hpp`, `Resources/data/dialogues.json`): `DialogueLibrary` parses and checks the trees (nodes with `lines`, `then`, `choices`, `present`, `goto`), `DialogueRunner` walks one (or plain lines) without SDL, `DialogueScreen` draws the runner and reads its keys. In `engine/src/AppDialogue.cpp`, `TalkTo(npc)` starts an NPC's lines or tree (the NPC's `then` runs when it ends), `ShowDialogue(lines)` is a plain message, `ShowResult` shows `say` lines and then the dialogue an effect asked for. `start_dialogue` only remembers the id (`m_NextDialogue`): dialogues never start inside a running effect. If an effect in a tree opens something else, the tree is over. `DialogueLibrary::ReadIds` must run before anything is parsed that can name a dialogue. `Presentables` (what `present` offers) is set by the game.
- **Screens** are built from `Ui::Picture`, `Ui::Label` (placed by its top left corner, wraps) and `Ui::List` (`engine/include/UiWidgets.hpp`); never give `Util::Text` an empty string, SDL_ttf fails on it. Panels are drawn by `tools/draw_panels.py`.
- **`GameContext`** (`engine/include/GameContext.hpp`, owned by `App` as `m_Game`) — the state rules work on: flags (stored in `GameFlags`), the player's items and money (the `Character`), an **event queue** (`Emit`, `TakeEvents`; `SetFlag` emits `FlagChanged` when the value changes, `GiveItem` emits `ItemObtained`), and **game modules** (`GameModule`: `SaveKey()`, `Save()`, `Load()`, `Reset()`), each saved in its own section of the save's `"modules"` object. Add a module with `AddModule`, find it with `GetModule<T>()`. Map and position are not in it yet (they live in `Map`/`Player`).
- **Rules** (`engine/include/Rules.hpp`, `App::m_Rules`) — conditions, effects and events by name, written in JSON and parsed once at load: `"if": [{"flag": "x"}, {"has_item": "Key"}]`, `"then": [{"set_flag": "y"}, {"say": "..."}]`. Each kind has a test/apply function and a `Check` that validates its argument; parse errors name the file and field (`npcs.json: NPC 103: then[0]: give_item: unknown item "Lamb"`) and broken parts are left out. Built in: `all`/`any`/`not` and the effect `{"if": [...], "then": [...], "else": [...]}`. `RegisterEngineRules` adds conditions `flag`, `not_flag`, `has_item`; effects `set_flag`, `clear_flag`, `give_item`, `take_item`, `say` (lines shown after the effects run), `warp` (`"MAP X Y"`), `shop`, `start_dialogue` (`RegisterDialogueRules`), and the condition `situation` (`RegisterStoryRules`); events `MapEntered{map}`, `NpcTalkedTo{npc}`, `DialogueEnded{npc,dialogue}`, `ItemObtained{item,count}`, `FlagChanged{flag,value}`, `PropExamined{map,prop,x,y}`, `ZoneEntered{zone,map}`, `SituationReached{situation}`. Effects that need the screen call **`ActionScreen`** (`OpenShop`, `Warp`, `StartDialogue`, `OpenScreen`), which `App` implements. **A new kind** = one `AddCondition`/`AddEffect` call and a `Describe` call with its typed argument (`KindInfo::spec`, an **`ArgSpec`**: `Name(source)`, `Names`, `Item`, `MapCell`, `Lines`, `Enum`, `Integer(min,max)`, `Bool`, `Object({...Key("field")})`, `List`), in the engine's or a module's `Register*Rules`, and a test in `RulesTest`. **A new event** = one `DescribeEvent(type, summary, {fields with types})` (it registers the event too; `AddEvent` remains for untyped ones). Where a name can come from is a **name source**: `Rules::AddNames("clue", list)` / `Names("clue")` (engine: `item`, `dialogue`, `screen`, `situation`; detective: `clue`, `suspect`; Lost Property: `person`, `thing`); flags and maps have none yet (the editors take them from `StoryIndex` and the maps).
- **NPC rules** (`engine/include/NpcRules.hpp`, parsed by `Map::LoadNPCsFromJSON`): `visibleIf` (conditions; checked every frame), `looks` (a list of `{"if": [...], "texture": "Boy_Wet"}`: drawn as the first that holds, else as `texture`), `dialogue` (a list of `{"if": [...], "lines": [...]}`, the first match is said; no `if` = always; or the id of a dialogue tree) and `then` (effects run when the dialogue closes). The pre-phase-4 fields (`action`, `actionData`, `flagToShow`, …) are errors that name their replacement. `flagOnInteract` remains only for line-of-sight NPCs. When it ends, `App::EndDialogue` copies the NPC's `then`, releases `m_ActiveNPC`, emits `DialogueEnded` and calls `RunEffects`.
- **Triggers** (`engine/include/Triggers.hpp`, a `GameModule`, `Resources/data/triggers.json`): `{"id", "on": EVENT, <field>: value, "if": [...], "then": [...], "once": true}`; fields must belong to the event (`"map": "Study"`). `App::ProcessEvents` runs them at the start of an overworld frame only (events from dialogue and menus wait until they close), for up to 8 rounds of follow-up events; `say` lines are shown in one dialogue. Fired `once` triggers are saved (`modules.triggers.fired`).
- **`Zones`** (`engine/include/Zones.hpp`, `Resources/data/zones.json`): named rectangles of a map; `App` asks `Enter` each overworld frame the player stands still and emits `ZoneEntered{zone,map}`. The preview draws them, `MapChecks::ZoneErrors` judges them, `NamesOfCells` counts them, and `CheckTriggers` checks the zone names triggers use (and, through `CheckTriggerNames`, any event field with a name source: a `situation`, a `clue`, a `dialogue`...).
- **`Story`** (`engine/include/Story.hpp`, a `GameModule` saved as `modules.story.reached`, `Resources/data/story.json`, optional): the story's outline. `quests` (`id`, `title`, `main`), `situations` (`id`, `quest`, `title`, `about`, `after`: situations reached first, `when`: conditions, `ends`) and `flags` (a registry: name → `about`, `situation`; `strictFlags`). A situation is reached (latched for good) the first time its `after` are reached and its `when` holds; `Update` does that in file order until nothing changes and emits `SituationReached{situation}` for each; the condition `situation` reads it. `App::ProcessEvents` calls `Update` at the start of every round; `InitGameLoad` calls `CatchUp` after a load (the same without events: an old save fires no triggers). Unknown ids in a save are dropped (renaming a situation is save-safe; no `SAVE_VERSION` bump). `SetUpGame` adds the module (`ReadIds` before the game's files are parsed, `Define` after its kinds), reading `story.json` with `LoadOwnDataFile` (the game's own folder only: never from `assets-from.txt`'s). Errors name the file and field; an `after` that closes a circle is reported and dropped. `StoryReach` reaches situations, `StoryIndex` indexes them (`StoryRef` kinds `situation`, `quest`), `ContentTools::CheckStoryOutline` judges them for `--check` (main quest: problems; side quests and flag-registry hints: warnings), `--schema` writes `story.schema.json`. Tests: `StoryTest`.
- **`GameDefinition`** (`engine/include/GameDefinition.hpp`): what a game adds to the engine: title, save folder, start position, modules, rules, whether the start menu has a bag and money (`HasBag`, `HasMoney`), what the title page says about a save (`AboutSave`), data files (`LoadDataFile`; `LoadOwnDataFile` for optional ones), its schemas, what can be shown in dialogue, and its screens. `DetectiveGame` is this game; `MakeGame()` makes it. `App` and `ContentTools::GameRuleSet` both call `SetUpGame`, so the tools always know the game's rules. **Detective things go in `DetectiveGame` and its modules, never in `App`.**
- **`RuleForm`** (`engine/include/RuleForm.hpp`, pure): one conditions or effects value as rows a person can change without JSON (paths are JSON pointers; a group holds a list, one object or nothing; `not` holds one). `Add` (the kind's `ArgSpec` default via `RuleForm::Default`), `SetKind`, `SetArg`, `Remove`, `RemoveSection`, `Move`, `Wrap`; `Errors()` are `Rules::Parse*`'s words; `Explain` says what holds now. Unchanged, `Value()` is the input. `KindCatalog` lists kinds for a place and names for an argument (`Choices(spec)`; `AddNames` for names only a tool knows, such as every flag in `StoryIndex`). `ArgValue` turns an argument into its boxes and back (giving back the same JSON when nothing changed). `RuleFormWidget::Draw` (ImGui) draws it; a host writes `form.Value()` through `JsonEdit` when it returns true. Tests: `RuleFormTest` (every rule of *The Finals* round-trips).
- **`StoryReach`** (`engine/include/StoryReach.hpp`): the maps, NPCs, flags, items, clues and screens a player could ever reach, from the data files alone (it follows a kind's `KindInfo` topic and use, so describe new kinds properly). `GameDefinition::CheckStory` judges it; `DetectiveGame` requires every clue findable and the culprit accusable and provable. Part of `--check`.
- **`StoryIndex`** (`engine/include/StoryIndex.hpp`): where each flag, item, clue, screen (every `KindInfo` topic) is set, read and cleared, each use with a **`StoryRef`** (`kind:id#/pointer`, e.g. `npc:101#/then/0/set_flag`, `trigger:first_clue#/if`, `data:case.json#/proof/1`, `map:StartLab#/4/3`; `StoryRef::Resolve` gives the file and the JSON pointer). It also lists which NPC or effect starts each dialogue tree, every trigger with its event fields, and fields that do nothing (`flagOnInteract` without `sightRange`). A game adds its own files with `GameDefinition::AddStoryUses` (`DetectiveGame`: case.json's suspects and proof). `ContentTools::GameRuleSet::Story()` builds it; `--story-report` is drawn from it; the editors will take their name lists from it.
- **Lost Property** (`games/lost_property/`, program `build/games/lost_property/LostProperty`): five things, four people; who holds what is the module `LostProperty` (`lost.json`; conditions `holds`, `has_something`, `served`; effects `hand_over`, `take_back`; event `HandedOver`). Words are in its `dialogues.json` and `lost.json`; pictures and music come from `tools/draw_art.py` there: change the script, not the PNGs. Tests: `tests/LostPropertyTest.cpp`, a program of its own (`LostPropertyTests`, because each program links one `MakeGame`), and `night.play`. To edit its maps, set `RPGENGINE_RESOURCE_DIR=games/lost_property/Resources` for `LostProperty --map-view MAP --edit`. The copy in the build folder has a `.copied-by-build` file, written by the game's CMake copy step (the sample's too), and the editor refuses to change it unless `--edit-copy` is given, because the next build overwrites it.
- **`TitleScreen`**: the saves and *New game* on the paper page, titled `GameDefinition::Title()` (also the window's title). Without saves the cursor is on *New game*, so play scripts just press Z.
- **`GameScreen`** (`engine/include/GameScreen.hpp`): a full screen of the game's own, by name (`Open`, `Close`, `Update`, `State` for play scripts: `screen.name`, `screen.<field>`). Opened from the start menu (`ScreenInfo::menuLabel`) or by the effect `open_screen`; `App::State::SCREEN`. The notebook (clues, people) and the accusation are the two.
- **`Casebook`** (`games/detective/Casebook.hpp`, a `GameModule`, saved as `modules.casebook.clues`): ordered clue ids without duplicates, defined in `clues.json` (id, name, description); `RegisterCasebookRules` adds `has_clue`, `add_clue` (both check the id) and the event `ClueAdded{clue}`.
- **`CaseFile`** (`games/detective/CaseFile.hpp`, a `GameModule`, saved as `modules.case.outcome`): `case.json` (suspects with `if`, culprit, proof, endings), the pure `CaseEvaluator::Evaluate`, the condition `case_outcome` and the event `Accused{suspect,outcome}`. `Accusation` (`games/detective/AccusationScreen.hpp`) is the steps without SDL; `AccusationScreen` draws them. A screen whose `EndsGame()` is true sends `App` back to the title (`App::ShowTitle`), and `InitGameLoad` resets everything a new game needs.

### Input and scripted runs

- **Game code reads the keyboard and frame time only through `GameInput`** (`engine/include/GameInput.hpp`: `IsKeyPressed`, `IsKeyDown`, `IfExit`, `DeltaMs`), never `Util::Input` / `Util::Time` directly; otherwise scripted runs can't drive it.
- `RPGEngine --script FILE.play [--out DIR]` (`engine/src/main.cpp`): parses the script (`PlayScript`), points `RPGENGINE_USER_DIR` at `<out>/user` (emptied of saves and settings first; the player's saves are never touched), and installs a `Playtest` as the `InputSource`. A scripted run uses a fixed 1/60 s frame time, doesn't wait between frames (`NextFrameAtOnce` in `main.cpp`), random seed 1 and volume 0, so the same script gives the same frames.
- Each frame `main` calls `Playtest::EndFrame(app.GetPlaytestHost())` after `App` has updated and drawn and before the frame is shown: the runner checks/dumps this frame and sets the next frame's keys. `App` is the `PlaytestHost` (`engine/src/AppPlaytest.cpp`): `Snapshot()` (the state JSON: `state`, `map`, `x`, `y`, `facing`, `moving`, `dialogue`, `choices`, `choice`, `money`, `flags`, `items`, `modules` = every module's save section), `render` = `Map::DrawnCounts()`: tiles, props, NPCs, items and vehicles drawn this frame, `drawn`, and `objects` on the map), `SaveScreenshot()` (`glReadPixels` → PNG), and `Do(effects)` for the script's `do` command (overworld only; parsed with the game's `Rules`). A new screen state needs a name in `StateName`; new state worth checking goes into `Snapshot()`.
- `Playtest` and `PlayScript` have no SDL or GL; `PlaytestTest` runs them against a fake game.

### Content tools (`engine/include/ContentTools.hpp`)

Headless functions behind the commands that `main` runs before any window opens (`RunContentTool`): `--check [DIR]` (all content checks, including that every image loads and can be drawn; exit 1 on problems; `warning:` lines don't fail it, now 9: 3 props too tall for the culling margin, 2 unused doors, 4 maps without music), `--map-image MAP|FILE|all` and `--map-palette` (maps and ids as PNGs in `mapview/`; see *Map preview*), `--schema DIR` (JSON Schemas from the rules), `--story-report [FILE]` (from `StoryIndex`: where each flag/clue/item is set and read, which NPC starts which dialogue tree, every trigger, fields that do nothing; things read but never set are problems, and "set but never read" lists only topics something can read), `--map-text MAP`, `--compare-dumps A B [--max-pixels N]` (the PNG dumps of two runs, paired by path: `ImageDiff`; exit 1 if a pair differs or a dump has no pair). `ContentTools::GameRuleSet` registers the same rules as the game with a no-op screen. Rule kinds carry documentation (`Rules::Describe(kind, KindInfo{summary, argument, topic, use, spec})`, events `DescribeEvent`); the schema (typed from each `ArgSpec`: types and the code's constants, never names from data files) and the story report come from it, and `ContentToolsTest` fails if a kind or an event has none or is untyped or if `Resources/schemas/` is out of date (regenerate with `RPGEngine --schema Resources/schemas`). `npcs.json`, `triggers.json` and `dialogues.json` point at the schemas with `"$schema"`.

### Map preview

Draws maps as the game does, without a window. None of it has GL; only `PngIO` uses SDL (SDL_image). All of it takes the resource root, so tests use a fixture folder (`tests/MapFixture.hpp`).

- `MapCatalog` reads the map-facing fields of tiles/props/npcs/items.json; it, `MapLayout` (placement), `DepthOrder` (z) and `MapCatalog::StaticSolid` (what blocks) are **the one place for these rules**: the running game (`Map`, `Prop`, `Character`) and the preview both use them.
- `check_map MAP|all` in a play script compares the running map (`Map::Placed`, `Map::IsWalkable`) with the preview (`MapParity::Differences`): position, size, depth, where the player can go. `map_parity.play` does it for every map; it guards the parts the two don't share (building the scene, NPC sprites, vehicles).
- `MapPreview::Build` (`engine/src/MapPreview.cpp`) turns a map's CSVs into a `Scene`: sprites, markers and `Diagnostic`s (`path:line:col: error|warning: text`, which VS Code's Problems panel reads). It never fails: a broken cell is an error and the rest is drawn. `MapPreview::ReadLayers` reads and checks the two CSVs for the preview, the viewer and `--check` alike; add layer checks there. `MapPreview::Render` / `RenderPalette` (`engine/src/MapRender.cpp`) draw with `Raster` (pure pixel drawing and a 3x5 font).
- `MapChecks` (`engine/include/MapChecks.hpp`) judges how maps are joined, for the preview, the viewer and `--check` alike: `WarpErrors` (one finding per mistake, reported at its line of `connections.txt`) and `Warnings` (an unused door, two warps from one cell, no way back, music that falls to `DEFAULT`, NPCs and items out of reach). Run a new warning on all real maps before adding it, and narrow it if it reports things that are fine. `MapSet` is the other maps and data files they read; the editor keeps one and calls `Refresh` (a map whose CSVs have another time, a data file whose bytes changed) before each rebuild, and `MapPreview::Build` puts the map it reads into it (`Put`). A check that reads a data file reads it through `MapSet::Data`.
- `Scene::covers` / `FootprintOf` say which cells a prop's visible pixels cover and which of them can be walked on (where a `999` may be needed); `CameraView` is the part of the map the game's window shows from a cell (it repeats `Map::WarpTo`: the player is always in the middle).
- `engine/src/MapCommands.cpp` has the two commands; their options are parsed by `CommandLine`. `.vscode/tasks.json` runs them; CI draws every map and uploads `mapview-linux`.
- `--map-view MAP` (`MapViewer`, a window with its own event loop and ImGui; not a game screen, so no `GameInput`) shows the same picture live. Its logic is `MapViewerModel`, tested headlessly: which files it depends on, keeping the last good picture while a file is broken, hover text and footprints, and one window per game at a time (`mapview/viewer.lock` holds the pid, the program's name and the Resources folder; a running viewer of the same folder keeps it, and `viewer.request` names the folder it is for). **After an edit only what changed is drawn again** (phase 21): while the data files' bytes are as they were, `MapViewerModel` keeps its catalog, grade, warps and `MapSet`; `MapPreview::ChangedPart` compares the old and new scenes' drawing (sprites in draw order, markers, zones, warp labels) and `RenderPart` draws that rectangle, which comes out pixel for pixel as a whole redraw because every drawing step lands in the same pixels wherever it is drawn from (keep it so: no drawing that depends on the image's size or on where a part starts); the viewer uploads it with `glTexSubImage2D` (`TakeRedrawn`). The legend, the camera, another map size or canvas, a changed image or `display.json` draw it all. `--map-view MAP --bench N` (`EditorBench`) times N edits and undos on a copy and checks the last picture. The viewer reads images a game's folder doesn't have from the folder its `Resources/assets-from.txt` names (`FallbackImages`, read-only), and so do `--check` and `--map-image` (since phase 22): the sample game's source folder takes the main game's pictures that way (Lost Property's its fonts), as its build copy does. The game does the same (`ResourcePaths::AssetsFrom`: `ResourcePath` and `ResourcePaths::Fallback`, which the image store, props and the player's, NPCs' and water's animation frames use), so a game runs on its source folder too; a path built from `Root()` for an image needs `Fallback`. `--screenshot FILE` draws it hidden, saves a PNG and quits: use it to check changes to the window (`--at X,Y` shows what pointing at that cell shows, `--camera X,Y` also the game's screen, `--person` the person window of the NPC there, `--play` that cell's right-click menu, `--state start|flag1,flag2` the map at that moment of the story). The VS Code button runs a copy of the exe (`tools/viewer_copy.cmake`).

### Map editor (phase 4.9)

The viewer's **EDIT** switch (`--map-view MAP --edit`). Design: `docs/superpowers/specs/2026-12-19-map-editor-design.md`.

- `MapEditor` has the rules, as pure functions from a `Scene` to a `MapEdit` (cells to change and a message; no cells = refused). New tools go there first, with tests in `MapEditorTest`. `Place` takes props, NPCs and items; `Move` (the Select tool's drag) moves one with its own walls as one step; `NpcNote` adds to the message where else an NPC stands (`MapViewerModel::PlacesOf` looks in every map), or that deleting it takes it out of the game.
- **People** (phase 17): `NpcEditor` (pure) has the rules for `npcs.json` entries: `FreeId` (100-199, then 1000-1999, free across props, NPCs and items), `Problem` of the **+ New person...** form (`PersonForm`), `NewEntry`, `LikeThis` (a copy without id and name), `Warnings` (fields the game doesn't read, a `flagOnInteract` never set, missing walk pictures) and `Summary` (the selected NPC's inspector, in words). `MapViewerModel::PlacePerson` writes the entry (`JsonEdit` through the `EditJournal`) and places it as **one** undo step (`Turn::cell`: a journal step that also changed the props layer; undo takes back the cell first, redo the file first). An NPC's optional `"name"` is its label in the editor, `--map-text` and the story report; the game doesn't show it.
- **Person window** (phase 19): `PersonWindow` (ImGui) edits every field of a selected NPC: name, picture, facing, `movement` (`NpcEditor::MovementOf/FromMovement`, which keep what didn't change), sight, and `visibleIf`, `then`, `dialogue[].if` and `looks[].if` with `RuleFormWidget` (flag names from `StoryIndex`, maps from the maps folder). Each change is `MapViewerModel::SetNpcField(id, field, value)` (null removes the field): one `JsonEdit` change through the journal, one undo step; values the game assumes when a field is missing aren't written. The viewer makes a `ContentTools::GameRuleSet` (and loads `items.json`) after taking the lock, for these forms.
- **Play from here** (phase 20): right-clicking a cell opens a menu whose **Play from here** writes `mapview/play/<map>_<x>_<y>.play` (`PlayFromHere::Script`: title, New game, one `do` with the story moment's flags and the warp, then `play`) and starts this same program on it with `--out mapview/play/run` (`ProcessLauncher::Launch(SelfPath(), ...)`, not waited for; its output in `mapview/play/run.log`). `PlayFromHere::Problem` refuses a blocked cell or a door. `tests/play/from_here.play` is `Script(..., Ending::CHECK)` for ExamOffice 8,7 (`PlayFromHereTest` keeps the two the same: regenerate the file if the script changes).
- **Story moments**: `StoryState` (a set of flags; `Holds(conditions)` swaps them into `GameFlags` only while it evaluates) is what the toolbar's **story:** and `--state` show. `MapPreview::Build(..., holds)` leaves out NPCs whose `visibleIf` doesn't hold and draws the first `looks` entry that holds (`CatalogEntry::lookIf`), as `Map::Look` does; without `holds` it draws every NPC as its texture, as before.
- `MapDocument` is a CSV's exact text: it changes single fields, writes at once through `SafeFile::Replace` (never over a file that changed outside), and keeps the undo steps. Don't write map CSVs any other way.
- `MapViewerModel::Do/Undo/Redo` join them to the picture: one document per layer, and `Edits::order` so that undo goes back through both in order (`MapEdit::ground` says which layer an edit is for). An edit with `MapEdit::grow` makes both layers bigger, as one step in both or in neither; `MapChecks::NamesOfCells` says what stops it at the left and the top (anything new that stores a map's cell numbers in a file must be added there). Editing is off (`WhyNotEditable`) while a half-typed file keeps the old picture up, and the CSV is copied to `mapview/backup/` before its first change.
- `NewMaps` makes a map's two CSVs; `AssetRegistry` adds entries to `props.json`/`tiles.json` as text (ids 600-899, the rest of the file keeps its bytes) and changes the ones it added. `MapViewerModel::Create/Save` call them.
- `WarpEditor` (pure) says which door and standing cell a click means, and edits the lines of `connections.txt`; `MapViewerModel::StartWarp/FinishWarp/RemoveWarp` write them.
- **Whole files** (data files, `connections.txt`) are written through **`EditJournal`** (`MapViewerModel::WriteFiles`): one user action is one step over one or more files, all or none, checked against what was read, copied to `mapview/backup/` before each file's first change; undo and redo go through the same `Edits::order` as the CSV steps (`Turn::journal`), so new props, tiles and warps can be undone. An outside change to a file ends only the steps that touched it (`EditJournal::Sync`). **`JsonEdit::Apply`** changes entries of a data file's list by id (`Change::Set/Insert/Remove`, a whole entry or one field) and leaves every other byte as it was (line endings, spacing, field order, one-line or multi-line style); `Locate` gives an entry's or field's line and column. Use them for any new editor that writes JSON.
- `MapEditPanel` (tools, list, selection) and `MapForms` (the two forms) are only ImGui. `--prop ID --at X,Y --screenshot FILE` draws it with a prop in hand.

### Colour grade (the noir look)

- `Resources/data/display.json` → `"colorGrade"`: `mode` (`"noir"` or `"none"`), `contrast`, `black`, `white`, `tint` `[r,g,b]`, `vignette`. `ColorGrade` (`engine/include/ColorGrade.hpp`) parses it with errors naming the field and holds the maths (`Gray`), tested headlessly; `ColorGradePass` (GL) copies each finished frame into a texture and redraws it through a grading shader. `main` calls it after `App` draws and before the play-script check, so screenshots show the graded frame. The art files stay in colour; `RPGEngine --no-grade` draws without the grade.
- The missing-texture check counts pixels in the ungraded copy (`ColorGradePass::ReadUngraded`), because the grade turns PTSD's pink gray.

### Paths

- `ResourcePaths` (`engine/include/ResourcePaths.hpp`) — `ResourcePath("UI/x.png")` / `ResourcePaths::Root()` for read-only data; found at startup as `$RPGENGINE_RESOURCE_DIR`, else `Resources/` next to the executable, else the source tree (`DEV_RESOURCE_DIR`), else `./Resources`. Use it for every asset path; there is no `RESOURCE_DIR` macro any more.
- `ResourcePaths::UserFile(name)` — per-user folder for saves and settings (`GameDefinition::SaveFolder`, so games don't share saves; `RPGEngine` for the detective game): `$RPGENGINE_USER_DIR`, else SDL's pref path (`%APPDATA%\RPGEngine`, `~/.local/share/RPGEngine`; saves in PokemonLikeEngine's `%APPDATA%\PokemonRIPOFF` are deliberately not migrated). Tests point `RPGENGINE_USER_DIR` at a temp folder.
- PTSD finds its shaders the same way (`PTSD/include/Util/AssetsPath.hpp`: `$PTSD_ASSETS_DIR`, `ptsd-assets/` next to the executable, then the source tree). This and the two shader lines in `PTSD/src/Util/Image.cpp` / `Text.cpp` are local PTSD changes.
- Map paths are absolute at runtime; saves store them relative to `Resources/`.

### Data and state

- `ItemDatabase` (`items.json`) — static, loaded at start; `ItemDatabase::Has(name)`. Items have a category, `GENERAL` or `KEY_ITEMS` (`ItemCategory` in `Item.hpp`), and no effects.
- `SaveSystem` (header-only, `engine/include/SaveSystem.hpp`) — `save_slot_<N>.json` (3 slots) in the per-user folder (`SaveSystem::SlotPath(n)`). Stores map, position, inventory, money, flags, looted items and module sections (`modules`). Saves carry `"version"` (`SAVE_VERSION`, now 3; none = 1); `MigrateSave` upgrades older JSON one version at a time before it is read (1 → 2 renames "Sword Dance"; 2 → 3 drops the party, PC box, heal spot and Pokémon items and renumbers Key Items from 2 to 1). **Changing the format** = raise `SAVE_VERSION`, add a `MigrateVNToVN+1` step and a test. `LoadGame` returns `false` for a missing, corrupt or newer-version file and then changes nothing (the slot starts a new game); a corrupt one is first copied to `save_slot_<N>.corrupt.json`. `SaveGame` writes `<path>.tmp` and renames it over the save, so an interrupted save leaves the old one; it returns `false` on failure, and `App` then says "The game could not be saved."
- Global state (being replaced by `GameContext` as code is touched): `GameFlags::Flags` (story flags), `LootedItems`, `GameConfig::DoorRouting`.
- `GameSettings` — `settings.json` in the per-user folder (volume).

### Maps

- Each map is `Resources/maps/<Name>_ground.csv` (tile IDs, see `GameConfig::TILE_*` and `tiles.json`) and `<Name>_props.csv` (`-1` = empty; otherwise an ID from `props.json`, `npcs.json` (100+, mirrored as `GameConfig::NPC_*`) or `items.json` (an item lying on the ground)). The three share one ID space; `DataConsistencyTest` checks IDs are unique and that every props layer uses only known ones. **Both layers must be the same rectangle** (pad with `-1`: no tile, no prop); `MapGrid` (`engine/include/MapGrid.hpp`) reads layers and bounds-checks every cell read (`MapGrid::CellAt`).
- `connections.txt` — warps, one per line: `srcMap srcX srcY -> destMap dstX dstY`. Add both directions.
- `bgm_mapping.json` — map name → music file.
- `GENERATED_CAVE` is produced by `MapGenerator`.

---

## 4. How to add content (data first, code last)

| To add | Edit |
| --- | --- |
| The screen's look (noir grade) | `Resources/data/display.json` `colorGrade` |
| An item | `Resources/data/items.json` (`id` unique across props/NPCs/items, `name`, `category` `GENERAL` or `KEY_ITEMS`, `texture`; `found`: its own lines instead of "Obtained 1x ...") |
| A conversation with choices | `dialogues.json`; the NPC's `"dialogue": "id"`, or the effect `start_dialogue` |
| An area that does something when entered | `Resources/data/zones.json` and a `ZoneEntered` trigger |
| A clue | `Resources/data/clues.json`, then `add_clue` somewhere |
| The suspects, the solution, the endings | `Resources/data/case.json` |
| A screen | a `GameScreen` made by `DetectiveGame::MakeScreen` and listed in `Screens()` |
| An NPC | the editor's **+ New person...** (then a click places them; **Edit this person...** for the rest), or `npcs.json` (`name`, `dialogue`, `visibleIf`, `looks`, `then`; + a `GameConfig::NPC_*` constant if code needs it), and its ID in a `_props.csv` |
| Something that happens on an event | a trigger in `triggers.json` (`on`, event fields, `if`, `then`, `once`) |
| The story's outline: quests, situations, what each flag means | `Resources/data/story.json` (`docs/CONTENT.md`, "The story's outline"); `SituationReached` triggers and the condition `situation` react to it |
| A condition, effect or event kind | an `AddCondition`/`AddEffect` call **and a `Describe` call with an `ArgSpec`** (an event: `DescribeEvent`) in `RegisterEngineRules` (engine) or a module's `Register*Rules`; a test in `RulesTest`; then `RPGEngine --schema Resources/schemas` |
| To see a map | `RPGEngine --map-image MAP`, or the VS Code task `map: preview this map`; ids: `--map-palette` (`docs/CONTENT.md`, "A map") |
| A prop or ground tile | the editor's **+ New prop/tile...**, or an entry in `props.json`/`tiles.json` |
| A map | the editor's **New map...**, or `_ground.csv` + `_props.csv`, `connections.txt`, `bgm_mapping.json` |

Every name used across files (items given by NPCs, items sold) must exist. `DataConsistencyTest` checks this.

## 5. Conventions and rules

- C++17, classes `PascalCase`, members `m_Name`, statics `s_Name`, 4-space indent. Format new and changed code with the root `.clang-format`; existing files haven't been reformatted, so don't reformat lines you aren't changing.
- Prefer moving hard-coded data into `Resources/data/*.json` over adding constants to code.
- Randomness comes from `GameContext::Random()` (`RandomService`: the same seed gives the same numbers on every platform; seed 1 in scripted runs), never `rand()`. Only `MapGenerator` has its own generator.
- Keyboard and frame time come from `GameInput`, not `Util::Input` / `Util::Time` (see §3).
- Don't commit: `build/`, `build-*/`, `dist/`, `save_slot_*.json`, `settings.json`, editor swap files (all in `.gitignore`).
- Don't edit `PTSD/` for game features.
- Keep `README.md` in sync, including its roadmap table.
- Keep `docs/DETECTIVE_PLAN.md` current: if a phase's scope changes or an open question is decided, record it there.

---

## 6. Current state and roadmap

Verified on Windows (MinGW) after phase 22: 499 tests pass with `ctest`, `RPGEngine --check` reports no problems (9 warnings), `--map-image all` draws every map without errors and matches the running game (StartLab and NTUT, compared by pixel), and the play scripts `new_game`, `talk_to_ta`, `bag`, `map_edges`, `clues`, `exam_office`, `notebook`, `accusation`, `zones`, `first_case` (the whole case on foot), `ta_after_chief` (the TA's clue when the Chief's card came first), `render_counts`, `map_parity`, `from_here` (the map viewer's Play from here script, with checks) and `story` (story.json's situations reached as the case begins) pass with `--hidden` and the noir grade (title → new game → stairs, with a once-only `MapEntered` trigger; NPC dialogue, its once-only item, the clue a `DialogueEnded` trigger adds, and flagged second dialogue; start menu and bag; walking to the edges of StartLab and FirstRoute; the exam office: in by the hallway door, its people, folders and three clues, and out). The play scripts and map steps pass in Linux CI. The engine parts listed in §3 work: maps and warps, flag-conditioned NPC dialogue, line of sight, NPC actions, inventory, shop, saves (with corrupt-save handling and migration), runtime resource and user-folder paths, packaging. Not yet covered by a script: the shop and changing settings.

### Roadmap (`docs/DETECTIVE_PLAN.md`)

| Phase | Branch | Status |
| --- | --- | --- |
| 0 — Housekeeping: docs rewritten, `PokemonRIPOFF` → `RPGEngine` | `phase0/housekeeping` | merged |
| 1 — Foundation: `GameContext`, action registry (replaces `NPCAction` enum/switch), save `version` + migrations, Windows CI | `phase1/foundation` | merged |
| 2 — Remove the Pokémon game (tag `pokemon-final` = last version with it); items become General/Key Items; save v3 | `phase2/remove-pokemon` | merged |
| 3 — Scripted play-testing: `GameInput`, play scripts (`--script`), state dumps and screenshots | `phase3/scripted-playtest` | merged |
| 4 — Conditions / effects / events in JSON (`Rules` replaces the action registry), `triggers.json`, minimal `Casebook` | `phase4/conditions-effects` | merged |
| 4.5 — Stabilise: audio without a device, map layer sizes, `.PNG` paths, atomic saves, play scripts in CI | `phase4.5/stabilise` | merged |
| 4.6 — Noir look: `display.json` colour grade drawn over every frame; art and content-tool decisions | `phase4.6/noir-look` | merged (art replacement continues) |
| 4.7 — Map preview: `--map-image`, `--map-palette`, VS Code tasks, `--map-view` window (`docs/superpowers/specs/2026-12-14-map-editing-design.md`; plan in `docs/superpowers/plans/`) | `phase4.7/map-preview`, then `phase4.7/map-tools` (fixes after two people used it: warp checks, footprints, warnings) | merged |
| 4.9 — Map editor: A, ground tiles, props and walls in the viewer; B, new maps and forms for new props and tiles (before 4.8) | `phase4.9/map-editor` | merged |
| 4.8 — Map parity: play-script check that the preview matches the running game, then `Map` on the shared placement code | `phase4.8/map-parity` | merged |
| 5 — Dialogue trees with choices (`dialogues.json`, `DialogueRunner`, dialogue screen out of `App`) | `phase5/dialogue-trees` | merged |
| 6 — Clues, Notebook screen, presenting clues | `phase6/notebook` | merged |
| 7 — `case.json`, `CaseEvaluator`, accusation and ending screens | `phase7/accusation` | merged |
| 8 — Trigger zones (`zones.json`); the Tiled loader is deferred, the map editor does its job | `phase8/zones` | merged |
| 9 — The first case, *The Finals*: content, `StoryReach`, title page, a script that plays it all | `phase9/first-case` | merged |
| 10 — `engine/` and `games/` split, a sample game, seeded `RandomService` | `phase10/engine-split` | merged |
| 11 — Editor safety: build copies refuse edits, one viewer per game, `FallbackImages` for the sample | `phase11/editor-safety` | done, not merged |
| 12 — The TA's clue whatever the order (found by searching the story in every order) | `phase12/ta-lockout-fix` | done, not merged |
| 13 — Measure drawing: `--perf`, `render.*` counts, `--compare-dumps` (local gate, CI for information) | `phase13/render-measure` | done, not merged |
| 14 — Story index: `StoryIndex`/`StoryRef`, a correct story report (case.json, `looks`, dialogue trees, every trigger) | `phase14/story-index` | done, not merged |
| 15 — JSON edits and undo across files: `JsonEdit`, `EditJournal`; new props, tiles and warps can be undone | `phase15/json-journal` | done, not merged |
| 16 — Typed kind metadata: `ArgSpec` on every kind and event, name sources, typed schemas | `phase16/kind-metadata` | done, not merged |
| 17 — NPC names and New person: optional `"name"`, the New person form, *New person like this*, the NPC inspector | `phase17/npc-names` | done, not merged |
| 18 — Rule form: `RuleForm`, `KindCatalog`, `RuleFormWidget` (conditions and effects without JSON) | `phase18/rule-form` | done, not merged |
| 19 — Person window: every NPC field and their quest flags without JSON; the map at a story moment (`--state`) | `phase19/npc-inspector` | done, not merged |
| 20 — Play from here: the play-script command `play`, `PlayFromHere`, `ProcessLauncher`; games run on their source folders (`assets-from.txt`) | `phase20/play-from-here` | done, not merged |
| 21 — Editor latency: only the part an edit changed is drawn and uploaded; data kept while unchanged; `--bench N` | `phase21/editor-latency` | done, not merged |
| 22 — Story module: `story.json` (quests, situations, a flag registry), the `Story` module, `situation`, `SituationReached` | `phase22/story-module` | done, not merged |

Update this table when a phase starts or merges.

### Notes

- The user folder is `%APPDATA%\RPGEngine`; old Pokémon saves are not copied over. `MigrateLegacyUserFiles` still copies saves from the working directory (pre-user-folder builds).
- A `build/` folder configured elsewhere (the repo used to live in `Desktop\UniHW\RPGEngine`) is rejected by CMake; configure a fresh one.
- Leftovers of the old world: Pokémon-named images and files (`PokeMart` map and textures, `PokemonGym`, `PokeCentre`, `NTUT_Ball`, `OakLabFloor`, `PROP_POKEMONGYM`); the Oak, Poké Ball and PC sprites are already replaced (`CaseFile`, `StudentCard`, `FilingCabinet` drawn by `tools/draw_sprites.py`; `Chief` is the officer sprite `Security1` recoloured by the same script, so still old art). The filing cabinet (prop 89) has no interaction. They go with the art replacement: the current look and sizes stay, and each image is replaced by original art of the same name and pixel size (`docs/ART.md`: rules and the list of images in use, Pokémon-specific ones first; `tools/art_inventory.py` regenerates it). Dialogue no longer mentions Pokémon or battles; former battle flags became `questioned_*`/`confronted_*` and each gives a clue through `triggers.json`.
- Volume changes are skipped (logged once) when SDL_mixer has no audio device (`GameSettings::AudioIsOpen`); the game runs silent.
- Scripted runs sometimes end with a segmentation fault after the report is written (about 1 run in 6 on Windows; the exit code is then 139, not 0). It is audio at shutdown: with `SDL_AUDIODRIVER=dummy` it didn't happen in 12 runs, and it never happens under `gdb`. Likely cause: PTSD's static `BGM`/`SFX` asset stores free their `Mix_Music`/`Mix_Chunk` during static destruction, after `Context`'s destructor has already called `Mix_CloseAudio`, `Mix_Quit` and `SDL_Quit`. Closing audio earlier in `main` made every run crash, so the fix is to empty those stores before `Context` is destroyed (phase 4.5).


### Infrastructure

- Windows Release zips are made locally (`cpack`); CI builds and tests on Windows but only packages Linux on version tags.
- Play scripts run in CI on Linux only; Windows CI would need `--hidden` and a GPU-less OpenGL, not tried.
- CI warns that its actions still run on Node 20 (deprecated) and that MSYS2 recommends UCRT64 over MINGW64; update `ci.yml` before those stop working.
- Decide whether `README.pdf` belongs in git.
- Splitting `App.cpp` into per-state scenes is still worthwhile; do it as new screens (Notebook, Accusation) are added rather than as a separate rewrite.
