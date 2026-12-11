# CLAUDE.md — RPGEngine

A top-down RPG engine in C++17 built on **PTSD** (Practical Tools for Simple Design, an SDL2 + OpenGL framework from NTUT's OOP course). Most game content is data-driven from `Resources/`.

**Where this repo is going:** RPGEngine is a copy of PokemonLikeEngine (same history up to `d023334`), being turned into a **detective game**: explore, question people, collect clues, accuse the culprit. No battles. The roadmap is **`docs/DETECTIVE_PLAN.md`** (phases 0–10); read it before starting any feature work. Its *Direction* section is binding: a **game-driven engine** — build only what the detective case needs, but as reusable engine pieces (engine code never names detective or Pokémon concepts; new code takes a `GameContext&`, not globals; content errors name file and field). ECS, chunking, culling, fixed timestep, profiling and a custom editor are deliberately deferred.

The Pokémon game was removed in phase 2; the git tag `pokemon-final` is its last version. What's left is the engine plus the old maps and NPCs as a test world. The executable is `RPGEngine`.

This file describes the repo as of phase 3 (branch `phase3/scripted-playtest`, 2026-12-12). If you change something listed here, update this file in the same commit.

### Working on the plan

- One phase = one branch (`phase<N>/<topic>`) = one pull request to `origin` (`MrAAAswat/RPGEngine`). `upstream` is the original PokemonLikeEngine; push is disabled there.
- Each phase ships headless tests for its logic, a `CLAUDE.md` update, and a play-test before merging.
- New game rules go in plain classes with no SDL/rendering that take a `GameContext&` (as the `ActionRegistry` handlers do), so they can be tested headlessly; `App` only draws and reads input. Each phase also adds play scripts (`tests/play/`) for what it changes on screen.
- New content is data-first: `Resources/data/*.json` (`triggers.json`, `dialogues.json`, `clues.json`, `case.json` are planned; maps move to Tiled `.tmj` in phase 8), checked by `DataConsistencyTest`.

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
- Game code under `src/` is built once as the static library `RPGEngineCore`; the game (`main.cpp`) and the tests both link it.

### Verifying a change

```bash
cmake --build build -j4                         # builds the game and RPGEngineTests
ctest --test-dir build/tests --output-on-failure
```

1. The build must succeed with no new warnings.
2. All tests in `tests/` must pass. They run headlessly (no window) against the real `Resources/`: resource/user-folder paths, `GameContext` (flags, items, module save sections), every NPC action through the `ActionRegistry` with a recording `ActionScreen`, NPC lifetime, save round-trip, corrupt saves, save versions and migrations (including a Pokémon-era save), exact-case asset names, and **data consistency** (every `npcs.json` action is registered and its data valid, item names resolve, IDs are unique across props/NPCs/items, every map props layer uses known IDs). Add a test with each logic or data fix. New test files go in `TEST_FILES` in `files.cmake`; tests call `InitDatabasesOnce()` from `tests/TestHelpers.hpp`, which also has `TestCharacter` (a player without sprites) and `RecordingScreen` (a fake `ActionScreen`).
3. GitHub Actions (`.github/workflows/ci.yml`) runs the same build and tests on Ubuntu 24.04 and on Windows (MSYS2 MinGW-w64) for every push and pull request, and checks the `cmake --install` layout on Linux. A `v*` tag builds Release and attaches the Linux zip to a GitHub release. Run the tests locally first anyway.
4. **Play scripts** check the running game: input, screens and their wiring. After a change to UI, maps, input or anything `App` does, run every script in `tests/play/`:
   ```bash
   for s in tests/play/*.play; do ./build/RPGEngine --script "$s"; done   # prints PASSED/FAILED per script
   ```
   A run opens the window, ignores the real keyboard, and writes `playtest/<script>/`: `report.txt` (every check), and `<name>.json` + `<name>.png` for each `dump` (read the PNGs to see the screen). Exit code 0 = passed, 1 = a check failed or the run stopped, 2 = the script has errors. Commands are documented in `include/PlayScript.hpp` (`wait`, `press`, `hold`, `walk`, `wait_until`, `expect`, `dump`, debug `flag`/`give`/`warp`/`action`, `quit`). Add a script for each new screen or interaction. Feel, timing and sound still need a person; say so in your summary.

---

## 2. Layout

```
include/, src/      Game code (one .hpp/.cpp pair per class, PascalCase)
tests/              googletest tests (own CMakeLists.txt; target RPGEngineTests)
tests/play/         Play scripts (*.play) run with RPGEngine --script; output in playtest/ (ignored)
files.cmake         Explicit list of src/, include/ and tests/ files — ADD NEW FILES HERE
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

`main.cpp` is added in `CMakeLists.txt`, not `files.cmake`. A new `.cpp` that isn't in `files.cmake` is silently not compiled.

---

## 3. Architecture

Everything under `src/` is engine or test-world code: the Pokémon game was removed in phase 2 (tag `pokemon-final` has it). The maps, NPCs and items in `Resources/` are the old game's world with its Pokémon parts taken out; they are a test world until the first case replaces them (phase 9).

### App (`App.cpp` + `AppDialogue.cpp`) — top-level state machine

`App::State`: `START → TITLE → UPDATE` (overworld) and from there `DIALOGUE`, `START_MENU`, `INVENTORY_MENU`, `SHOP`, `SETTINGS`, `END`. `App::Update()` dispatches to one `Process<State>State()` per state.

- `App::Start()` copies saves/settings from older versions into the user folder (`ResourcePaths::MigrateLegacyUserFiles`), then loads `ItemDatabase`, settings and the title screen.
- `App::InitGameLoad(slot)` clears the flags, then loads a save slot (or starts a new game) — called once per run; there is no return-to-title.
- Overworld: `HandleOverworldInteraction` (NPCs, props, items on the ground), `HandleOverworldWarping` (doors).
- **NPC lifetime:** `Map` owns NPCs (`std::vector<std::shared_ptr<NPC>>`) and destroys them when a level loads. NPCs pass themselves on with `shared_from_this()` (`NPC` derives from `std::enable_shared_from_this`, so create them with `make_shared`). Anything that keeps an NPC beyond the current frame holds a `std::weak_ptr<NPC>`: `App::m_ActiveNPC` (open dialogue) and `Map::m_ApproachNPC` (an NPC walking up). Don't store raw `NPC*`.
- **Line of sight:** an NPC with `sight` in `npcs.json` that sees the player walks up (`Map::StartNPCApproach`) and starts its dialogue; its `flagOnInteract` is set so it doesn't do it again.
- Dialogue lives in `src/AppDialogue.cpp`. `OpenDialogue(lines, npc)` opens the box (the NPC's action runs when it closes); `ShowDialogue(lines)` is a plain message. Lines are `DialogueLine`s (text only for now; phase 5 adds choices).
- **`GameContext`** (`include/GameContext.hpp`, owned by `App` as `m_Game`) — the state rules work on: flags (stored in `GameFlags`), the player's items and money (the `Character`), and **game modules** (`GameModule`: `SaveKey()`, `Save()`, `Load()`, `Reset()`), each saved in its own section of the save's `"modules"` object. Add a module with `AddModule`, find it with `GetModule<T>()`. Map and position are not in it yet (they live in `Map`/`Player`).
- **NPC actions** are names in an **`ActionRegistry`** (`include/ActionRegistry.hpp`, `App::m_Actions`). When the last dialogue line closes, `ProcessDialogueState` copies the NPC's action out (`NPC::GetActionCall()` → `ActionCall{name, ActionArgs}`), releases `m_ActiveNPC`, and `RunNpcAction` runs the handler on the `GameContext`; dialogue it returns is shown. Handlers that need the screen call **`ActionScreen`** (`OpenShop`, `Warp`), which `App` implements. `RegisterEngineActions` has `SET_FLAG` (sets the NPC's `flagOnInteract`), `GIVE_ITEM` (once only when the NPC has a flag), `CHECK_ITEM`, `SHOP`, `WARP`. `"NONE"`/empty means no action. **A new action** = one `Register("NAME", handler)` call (plus a method on `ActionScreen` only if it needs the screen) and a test with `RecordingScreen`; `CheckNpcActions` reports names in `npcs.json` without a handler (logged at start, fails `DataConsistencyTest`).

### Input and scripted runs

- **Game code reads the keyboard and frame time only through `GameInput`** (`include/GameInput.hpp`: `IsKeyPressed`, `IsKeyDown`, `IfExit`, `DeltaMs`), never `Util::Input` / `Util::Time` directly; otherwise scripted runs can't drive it.
- `RPGEngine --script FILE.play [--out DIR]` (`src/main.cpp`): parses the script (`PlayScript`), points `RPGENGINE_USER_DIR` at `<out>/user` (emptied of saves and settings first; the player's saves are never touched), and installs a `Playtest` as the `InputSource`. A scripted run uses a fixed 1/60 s frame time, `srand(1)` and volume 0, so the same script gives the same frames.
- Each frame `main` calls `Playtest::EndFrame(app.GetPlaytestHost())` after `App` has updated and drawn and before the frame is shown: the runner checks/dumps this frame and sets the next frame's keys. `App` is the `PlaytestHost` (`src/AppPlaytest.cpp`): `Snapshot()` (the state JSON: `state`, `map`, `x`, `y`, `facing`, `moving`, `dialogue`, `money`, `flags`, `items`), `SaveScreenshot()` (`glReadPixels` → PNG), and the debug commands. A new screen state needs a name in `StateName`; new state worth checking goes into `Snapshot()`.
- `Playtest` and `PlayScript` have no SDL or GL; `PlaytestTest` runs them against a fake game.

### Paths

- `ResourcePaths` (`include/ResourcePaths.hpp`) — `ResourcePath("UI/x.png")` / `ResourcePaths::Root()` for read-only data; found at startup as `$RPGENGINE_RESOURCE_DIR`, else `Resources/` next to the executable, else the source tree (`DEV_RESOURCE_DIR`), else `./Resources`. Use it for every asset path; there is no `RESOURCE_DIR` macro any more.
- `ResourcePaths::UserFile(name)` — per-user folder for saves and settings: `$RPGENGINE_USER_DIR`, else SDL's pref path (`%APPDATA%\RPGEngine`, `~/.local/share/RPGEngine`; saves in PokemonLikeEngine's `%APPDATA%\PokemonRIPOFF` are deliberately not migrated). Tests point `RPGENGINE_USER_DIR` at a temp folder.
- PTSD finds its shaders the same way (`PTSD/include/Util/AssetsPath.hpp`: `$PTSD_ASSETS_DIR`, `ptsd-assets/` next to the executable, then the source tree). This and the two shader lines in `PTSD/src/Util/Image.cpp` / `Text.cpp` are local PTSD changes.
- Map paths are absolute at runtime; saves store them relative to `Resources/`.

### Data and state

- `ItemDatabase` (`items.json`) — static, loaded at start; `ItemDatabase::Has(name)`. Items have a category, `GENERAL` or `KEY_ITEMS` (`ItemCategory` in `Item.hpp`), and no effects.
- `SaveSystem` (header-only, `include/SaveSystem.hpp`) — `save_slot_<N>.json` (3 slots) in the per-user folder (`SaveSystem::SlotPath(n)`). Stores map, position, inventory, money, flags, looted items and module sections (`modules`). Saves carry `"version"` (`SAVE_VERSION`, now 3; none = 1); `MigrateSave` upgrades older JSON one version at a time before it is read (1 → 2 renames "Sword Dance"; 2 → 3 drops the party, PC box, heal spot and Pokémon items and renumbers Key Items from 2 to 1). **Changing the format** = raise `SAVE_VERSION`, add a `MigrateVNToVN+1` step and a test. `LoadGame` returns `false` for a missing, corrupt or newer-version file and then changes nothing (the slot starts a new game).
- Global state (being replaced by `GameContext` as code is touched): `GameFlags::Flags` (story flags), `LootedItems`, `GameConfig::DoorRouting`.
- `GameSettings` — `settings.json` in the per-user folder (volume).

### Maps

- Each map is `Resources/maps/<Name>_ground.csv` (tile IDs, see `GameConfig::TILE_*` and `tiles.json`) and `<Name>_props.csv` (`-1` = empty; otherwise an ID from `props.json`, `npcs.json` (100+, mirrored as `GameConfig::NPC_*`) or `items.json` (an item lying on the ground)). The three share one ID space; `DataConsistencyTest` checks IDs are unique and that every props layer uses only known ones.
- `connections.txt` — warps, one per line: `srcMap srcX srcY -> destMap dstX dstY`. Add both directions.
- `bgm_mapping.json` — map name → music file.
- `GENERATED_CAVE` is produced by `MapGenerator`.

---

## 4. How to add content (data first, code last)

| To add | Edit |
| --- | --- |
| An item | `Resources/data/items.json` (`id` unique across props/NPCs/items, `name`, `category` `GENERAL` or `KEY_ITEMS`, `texture`) |
| An NPC | `npcs.json` (+ a `GameConfig::NPC_*` constant if code needs it), place its ID in a `_props.csv`; its `action` must be a registered action name |
| An NPC action | a handler registered in `RegisterEngineActions` (engine) or a game module's `Register*Actions`; a test in `ActionRegistryTest` |
| A map | `_ground.csv` + `_props.csv`, `connections.txt`, `bgm_mapping.json` |

Every name used across files (items given by NPCs, items sold) must exist. `DataConsistencyTest` checks this.

## 5. Conventions and rules

- C++17, classes `PascalCase`, members `m_Name`, statics `s_Name`, 4-space indent. Format new and changed code with the root `.clang-format`; existing files haven't been reformatted, so don't reformat lines you aren't changing.
- Prefer moving hard-coded data into `Resources/data/*.json` over adding constants to code.
- Randomness currently uses `rand()` (seeded with 1 in scripted runs); don't add new kinds of RNG without a reason.
- Keyboard and frame time come from `GameInput`, not `Util::Input` / `Util::Time` (see §3).
- Don't commit: `build/`, `build-*/`, `dist/`, `save_slot_*.json`, `settings.json`, editor swap files (all in `.gitignore`).
- Don't edit `PTSD/` for game features.
- Keep `README.md` in sync, including its roadmap table.
- Keep `docs/DETECTIVE_PLAN.md` current: if a phase's scope changes or an open question is decided, record it there.

---

## 6. Current state and roadmap

Verified on Windows (MinGW) on `phase3/scripted-playtest`: 71 tests pass with `ctest`, and the play scripts `new_game`, `talk_to_ta` and `bag` pass (title → new game → stairs; NPC dialogue, its once-only item and flagged second dialogue; start menu and bag). The engine parts listed in §3 work: maps and warps, flag-conditioned NPC dialogue, line of sight, NPC actions, inventory, shop, saves (with corrupt-save handling and migration), runtime resource and user-folder paths, packaging. Not yet covered by a script: line of sight / walk-up, the shop, saving and loading a slot, settings.

### Roadmap (`docs/DETECTIVE_PLAN.md`)

| Phase | Branch | Status |
| --- | --- | --- |
| 0 — Housekeeping: docs rewritten, `PokemonRIPOFF` → `RPGEngine` | `phase0/housekeeping` | merged |
| 1 — Foundation: `GameContext`, action registry (replaces `NPCAction` enum/switch), save `version` + migrations, Windows CI | `phase1/foundation` | merged |
| 2 — Remove the Pokémon game (tag `pokemon-final` = last version with it); items become General/Key Items; save v3 | `phase2/remove-pokemon` | done, not yet merged |
| 3 — Scripted play-testing: `GameInput`, play scripts (`--script`), state dumps and screenshots | `phase3/scripted-playtest` (on top of phase 2) | done, not yet merged |
| 4 — `Condition` / `Effect` in JSON, `EventBus` + `triggers.json`, minimal `Casebook` | | next |
| 5 — Dialogue trees with choices (`dialogues.json`, `DialogueRunner`, dialogue screen out of `App`) | | not started |
| 6 — Clues, Notebook screen, presenting clues | | not started |
| 7 — `case.json`, `CaseEvaluator`, accusation and ending screens | | not started |
| 8 — Tiled (`.tmj`) maps with object layers for NPCs, props, warps, triggers | | not started |
| 9 — The first case (content, 3 maps, play-test) | | not started |
| 10 — `engine/` vs `games/detective/` split, seeded `RandomService` | | not started |

Update this table when a phase starts or merges.

### Notes

- The user folder is `%APPDATA%\RPGEngine`; old Pokémon saves are not copied over. `MigrateLegacyUserFiles` still copies saves from the working directory (pre-user-folder builds).
- The window title is PTSD's `TITLE` constant ("Practical Tools for Simple Design", `PTSD/include/config.hpp`). Changing it means a PTSD edit or an `SDL_SetWindowTitle` call from game code; do it when the game has a name.
- A `build/` folder configured elsewhere (the repo used to live in `Desktop\UniHW\RPGEngine`) is rejected by CMake; configure a fresh one.
- Leftovers of the old world that still work but mean nothing yet: the PC prop (89, no interaction), NPCs whose action became `NONE` (former healers and shopkeepers), `GameConfig` constants such as `PROP_POKEMONGYM`, `PROP_POKECENTER`. Replace them as the case content arrives.
- `InventoryMenu.cpp` and `ShopMenu.cpp` load `/UI/itemstorage_bg.PNG`; the file is `itemstorage_bg.png`, so this fails on Linux.
- The title screen draws a large green panel over slot 1 and an extra player sprite at the left edge (seen in play-script screenshots); not yet checked whether this is old behaviour.
- One scripted run (of about 30) ended with a segmentation fault after its last dump; not reproduced since. If it recurs, run under `gdb` to see whether it is in shutdown.


### Infrastructure

- Windows Release zips are made locally (`cpack`); CI builds and tests on Windows but only packages Linux on version tags.
- Play scripts don't run in CI yet: that needs a hidden window (Windows) and a virtual display such as `xvfb-run` (Linux).
- CI warns that its actions still run on Node 20 (deprecated) and that MSYS2 recommends UCRT64 over MINGW64; update `ci.yml` before those stop working.
- Decide whether `README.pdf` belongs in git.
- Splitting `App.cpp` into per-state scenes is still worthwhile; do it as new screens (Notebook, Accusation) are added rather than as a separate rewrite.
