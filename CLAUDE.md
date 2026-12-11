# CLAUDE.md — RPGEngine

A top-down RPG engine in C++17 built on **PTSD** (Practical Tools for Simple Design, an SDL2 + OpenGL framework from NTUT's OOP course). Most game content is data-driven from `Resources/`.

**Where this repo is going:** RPGEngine is a copy of PokemonLikeEngine (same history up to `d023334`), being turned into a **detective game**: explore, question people, collect clues, accuse the culprit. No battles. The roadmap is **`docs/DETECTIVE_PLAN.md`** (phases 0–8); read it before starting any feature work. Its *Direction* section is binding: a **game-driven engine** — build only what the detective case needs, but as reusable engine pieces (engine code never names detective or Pokémon concepts; new code takes a `GameContext&`, not globals; content errors name file and field). ECS, chunking, culling, fixed timestep, profiling and a custom editor are deliberately deferred.

Until phase 8, the code still contains the whole Pokémon game, and §3–§4 below still describe it. That code is **frozen, not developed**: keep it compiling and its tests green, but don't build new features on it, and nothing new (phases 1–7) may depend on it. The executable is `RPGEngine`.

This file describes the repo as of phase 1 (branch `phase1/foundation`, 2026-12-11). If you change something listed here, update this file in the same commit.

### Working on the plan

- One phase = one branch (`phase<N>/<topic>`) = one pull request to `origin` (`MrAAAswat/RPGEngine`). `upstream` is the original PokemonLikeEngine; push is disabled there.
- Each phase ships headless tests for its logic, a `CLAUDE.md` update, and a play-test before merging.
- New game rules go in plain classes with no SDL/rendering that take a `GameContext&` (as the `ActionRegistry` handlers do), so they can be tested headlessly; `App` only draws and reads input.
- New content is data-first: `Resources/data/*.json` (`triggers.json`, `dialogues.json`, `clues.json`, `case.json` are planned; maps move to Tiled `.tmj` in phase 6), checked by `DataConsistencyTest`.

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
- Include paths and **asset file names are case-sensitive on Linux**: PTSD headers are under `Util/`, `Core/`, not `util/`, and a JSON reference to `POKEBALL.png` doesn't find `Pokeball.png`. Windows hides these mistakes; `AssetNamesTest` compares names exactly, so it catches them on Windows too. Pokémon sprites are `Resources/Pokemon/<Species>_<front|back>_<1|2>.png` with the species name exactly as in `pokemon.json`. To change only the case of a tracked file on Windows, use `git mv -f old New`.
- A clean build has 5 known warnings in game code on Linux (3 unused parameters in `MapGenerator.cpp`, an unused `TypeToString` in `PokemonMenu.cpp`, an extra `;` in `Character.hpp`); MinGW reports the first 4. Don't add more.
- Game code under `src/` is built once as the static library `RPGEngineCore`; the game (`main.cpp`) and the tests both link it.

### Verifying a change

```bash
cmake --build build -j4                         # builds the game and RPGEngineTests
ctest --test-dir build/tests --output-on-failure
```

1. The build must succeed with no new warnings.
2. All tests in `tests/` must pass. They run headlessly (no window) against the real `Resources/`: resource/user-folder paths, type chart, damage, enemy AI, turn order, escaping, PP/Struggle, stat stages, battle event order, `GameContext` (flags, items, module save sections), every NPC action through the `ActionRegistry` with a recording `ActionScreen`, starters and buying Pokémon, stat formula, EXP/evolution, save round-trip, corrupt saves, save versions and migrations, a 2,000-battle soak test, exact-case asset names, and **data consistency** (every learnset move exists, every species knows a move by Lv 5, every `evolvesTo`/encounter/trainer species exists, `types.json` covers all 18 types, every `npcs.json` action is registered and its data valid). Add a test with each logic or data fix. New test files go in `TEST_FILES` in `files.cmake`; tests call `InitDatabasesOnce()` from `tests/TestHelpers.hpp`, which also has `TestCharacter` (a player without sprites) and `RecordingScreen` (a fake `ActionScreen`).
3. GitHub Actions (`.github/workflows/ci.yml`) runs the same build and tests on Ubuntu 24.04 and on Windows (MSYS2 MinGW-w64) for every push and pull request, and checks the `cmake --install` layout on Linux. A `v*` tag builds Release and attaches the Linux zip to a GitHub release. Run the tests locally first anyway.
4. UI, maps and animation can only be checked by running the game. Say so in your summary if you couldn't.

---

## 2. Layout

```
include/, src/      Game code (one .hpp/.cpp pair per class, PascalCase)
tests/              googletest tests (own CMakeLists.txt; target RPGEngineTests)
files.cmake         Explicit list of src/, include/ and tests/ files — ADD NEW FILES HERE
CMakeLists.txt      Uses PTSD from ./PTSD (FETCHCONTENT_SOURCE_DIR_PTSD); writes build/compile_commands.json
.github/workflows/  CI: Linux Debug build + tests
.clang-format       Formatting for new and changed code
PTSD/               Vendored, locally modified framework. Don't edit unless the task is about PTSD.
Resources/
  data/             JSON game data (see §4)
  maps/             <Name>_ground.csv + <Name>_props.csv per map, connections.txt
  trainers.json     Trainer parties
  Pokemon/, Battle_anim/, UI/, audio/, tiles/, props/, npcs/, player/, ...  assets
  PotentialAssests/ Unused candidate assets
```

`main.cpp` is added in `CMakeLists.txt`, not `files.cmake`. A new `.cpp` that isn't in `files.cmake` is silently not compiled.

---

## 3. Architecture

**Engine (keep and build on):** App state machine, `GameContext`, `ActionRegistry`, dialogue, NPCs, maps and warps, `GameFlags`, inventory/items, `SaveSystem`, `ResourcePaths`, settings, title/start menus.
**Pokémon game (frozen until phase 8):** `Pokemon`, `BattleManager`, `BattleUI*`, `BattleAnimator`, `PokeballAnimator`, `TypeChart`, `MoveDatabase`, `PokemonDatabase`, `TrainerDatabase`, `PokemonMenu`, `PCMenu`, catching, starters, wild encounters, `NpcActions` (the Pokémon game's NPC actions). The *Battle* subsection below is reference only.

### App (`App.cpp` ~900 lines + `AppDialogue.cpp`) — top-level state machine

`App::State`: `START → TITLE → UPDATE` (overworld) and from there `DIALOGUE`, `START_MENU`, `POKEMON_MENU`, `INVENTORY_MENU`, `BATTLE`, `SHOP`, `PC`, `SETTINGS`, `END`. `App::Update()` dispatches to one `Process<State>State()` per state.

- `App::Start()` copies saves/settings from older versions into the user folder (`ResourcePaths::MigrateLegacyUserFiles`), then initialises databases (`MoveDatabase`, `PokemonDatabase`, `TrainerDatabase`, `ItemDatabase`), settings and the title screen.
- `App::InitGameLoad(slot)` clears the flags, then loads a save slot (or starts a new game) — called once per run; there is no return-to-title.
- Overworld: `HandleOverworldInteraction` (NPCs, props such as the PC), `HandleOverworldWarping` (doors), `HandleOverworldEncounters` (wild battles on grass).
- **NPC lifetime:** `Map` owns NPCs (`std::vector<std::shared_ptr<NPC>>`) and destroys them when a level loads. NPCs pass themselves on with `shared_from_this()` (`NPC` derives from `std::enable_shared_from_this`, so create them with `make_shared`). Anything that keeps an NPC beyond the current frame holds a `std::weak_ptr<NPC>`: `App::m_ActiveNPC` (open dialogue) and `Map::m_ApproachNPC` (a trainer walking up). Don't store raw `NPC*`.
- Dialogue lives in `src/AppDialogue.cpp`. `OpenDialogue(lines, npc)` opens the box (the NPC's action runs when it closes); `ShowDialogue(lines)` is a plain message. Lines are `DialogueLine`s: text, or `LearnMove`/`Evolve` steps for field level-ups (Rare Candy).
- **`GameContext`** (`include/GameContext.hpp`, owned by `App` as `m_Game`) — the state rules work on: flags (stored in `GameFlags`), the player's items and money (the `Character`), and **game modules** (`GameModule`: `SaveKey()`, `Save()`, `Load()`, `Reset()`), each saved in its own section of the save's `"modules"` object. Add a module with `AddModule`, find it with `GetModule<T>()`. Map and position are not in it yet (they live in `Map`/`Player`).
- **NPC actions** are names in an **`ActionRegistry`** (`include/ActionRegistry.hpp`, `App::m_Actions`). When the last dialogue line closes, `ProcessDialogueState` copies the NPC's action out (`NPC::GetActionCall()` → `ActionCall{name, ActionArgs}`), releases `m_ActiveNPC`, and `RunNpcAction` runs the handler on the `GameContext`; dialogue it returns is shown. Handlers that need the screen call **`ActionScreen`** (`OpenShop`, `Warp`, and for Pokémon `SetRespawnPointHere`, `StartTrainerBattle`, `OfferStarter`), which `App` implements. `RegisterEngineActions` has `GIVE_ITEM`, `CHECK_ITEM`, `SHOP`, `WARP`; `NpcActions::RegisterPokemonActions` has `HEAL`, `BATTLE`, `SELECT_STARTER`, `BUY_POKEMON`. `"NONE"`/empty means no action. **A new action** = one `Register("NAME", handler)` call (plus a method on `ActionScreen` only if it needs the screen) and a test with `RecordingScreen`; `CheckNpcActions` reports names in `npcs.json` without a handler (logged at start, fails `DataConsistencyTest`).
- `NpcActions` (`include/NpcActions.hpp`) holds the Pokémon rules behind those actions (healing, starters, selling Pokémon); the starters and the Pokémon for sale are hard-coded there.

### Battle (Pokémon, frozen)

- `BattleManager` — pure rules: damage, turn order (speed ties are a coin flip), PP/Struggle, status conditions, stat stages (−6..+6 on Attack, Defense, Sp. Atk, Sp. Def, Speed, accuracy, evasion; stored on `Pokemon`, not saved, reset when a Pokémon enters battle or switches in; main-series multipliers), catching, escaping (`TryEscape`: main-series formula, a failed attempt costs the turn), EXP, level-up moves, evolution. States: `SELECTING_ACTION`, `SELECTING_MOVE`, `EXECUTING_PLAYER_TURN`, `EXECUTING_ENEMY_TURN`, `SHOWING_MESSAGE`, `BATTLE_WON`, `BATTLE_LOST`, `CATCHING`, `BATTLE_ESCAPED`. Enemy move choice is `ChooseEnemyMove()`: wild Pokémon pick at random; trainers pick the highest `ExpectedDamageScore` (power × STAB × effectiveness × accuracy × attack/defense), random among ties, random if nothing does damage.
- `TypeChart` — type effectiveness loaded from `Resources/data/types.json` (18 types; pairs not listed are 1×).
- `BattleUI` — the battle screen, one class split over five files: `BattleUI.cpp` (setup, `Update()`, HP/EXP bars, intro, panels, sprites), `BattleUIFight.cpp` (command menu, move menu, Run, "forget a move?"), `BattleUIBag.cpp` (bag, throwing balls, catch animation), `BattleUIParty.cpp` (switching, using an item on a Pokémon) and `BattleUIMessages.cpp` (the event queue, then next turn / next trainer Pokémon / win / loss). `Update()` calls one `Update<State>()` per `UIState`; a handler returns `true` to end the frame without `UpdateMenuVisibility()`. `BattleAnimator` / `BattleAnimation` / `PokeballAnimator` — animations.
- **Manager → UI communication is typed events** (`include/BattleEvent.hpp`): `Message` (one line of text), `PlayAnimation{key, playerSide}`, `HpChanged{playerSide, hp}`, `LevelUp`, `RefreshPlayer`, `LearnMove{move, partyIndex}`. `TurnResult::events` holds a turn's events in order (`Say()` / `Add()` to build, `Text()` joins the messages for tests and logs); `UseItem`/`SwitchPlayerPokemon` leave theirs for `TakePendingEvents()`; `LevelUpEvents()` is shared by battle and field level-ups. `BattleUI` keeps a `std::deque<BattleEvent>` and plays them in its `WAITING_TEXT` state (`QueueMessage` / `QueueEvents` add to it). A new kind of event needs a case in that switch.

### Paths

- `ResourcePaths` (`include/ResourcePaths.hpp`) — `ResourcePath("UI/x.png")` / `ResourcePaths::Root()` for read-only data; found at startup as `$RPGENGINE_RESOURCE_DIR`, else `Resources/` next to the executable, else the source tree (`DEV_RESOURCE_DIR`), else `./Resources`. Use it for every asset path; there is no `RESOURCE_DIR` macro any more.
- `ResourcePaths::UserFile(name)` — per-user folder for saves and settings: `$RPGENGINE_USER_DIR`, else SDL's pref path (`%APPDATA%\RPGEngine`, `~/.local/share/RPGEngine`; saves in PokemonLikeEngine's `%APPDATA%\PokemonRIPOFF` are deliberately not migrated). Tests point `RPGENGINE_USER_DIR` at a temp folder.
- PTSD finds its shaders the same way (`PTSD/include/Util/AssetsPath.hpp`: `$PTSD_ASSETS_DIR`, `ptsd-assets/` next to the executable, then the source tree). This and the two shader lines in `PTSD/src/Util/Image.cpp` / `Text.cpp` are local PTSD changes.
- Map paths are absolute at runtime; saves store them relative to `Resources/`; `encounters.json` keys are `"Resources/" + relative path`.

### Data and state

- `Pokemon` — stats computed from species base stats and level with the standard formula; moves with PP; status; held item; caught ball.
- `PokemonDatabase` (`pokemon.json`), `MoveDatabase` (`moves.json`, `STRUGGLE_MOVE`), `TypeChart` (`types.json`), `TrainerDatabase` (`trainers.json`), `ItemDatabase` (`items.json`), `ItemHelper` (item effects) — static singletons loaded at start.
- `SaveSystem` (header-only, `include/SaveSystem.hpp`) — `save_slot_<N>.json` (3 slots) in the per-user folder (`SaveSystem::SlotPath(n)`). Stores map, position, party, PC box, inventory, money, flags, looted items and module sections (`modules`). Saves carry `"version"` (`SAVE_VERSION`, now 2; none = 1); `MigrateSave` upgrades older JSON one version at a time before it is read (1 → 2 renames "Sword Dance"). **Changing the format** = raise `SAVE_VERSION`, add a `MigrateVNToVN+1` step and a test. `LoadGame` returns `false` for a missing, corrupt or newer-version file and then changes nothing (the slot starts a new game).
- Global state (being replaced by `GameContext` as code is touched): `GameFlags::Flags` (story flags), `LootedItems`, `GameConfig::DoorRouting`.
- `GameSettings` — `settings.json` in the per-user folder (volume).

### Maps

- Each map is `Resources/maps/<Name>_ground.csv` (tile IDs, see `GameConfig::TILE_*` and `tiles.json`) and `<Name>_props.csv` (`-1` = empty; otherwise a prop ID from `props.json`, or an NPC ID from `npcs.json` — NPC IDs are 100+ and mirrored as `GameConfig::NPC_*`).
- `connections.txt` — warps, one per line: `srcMap srcX srcY -> destMap dstX dstY`. Add both directions.
- `bgm_mapping.json` — map name → music file. `encounters.json` — keyed by map path (`"Resources/maps/level"`) → `{species, minLevel, maxLevel, weight}`.
- `GENERATED_CAVE` is produced by `MapGenerator`.

---

## 4. How to add content (data first, code last)

| To add | Edit |
| --- | --- |
| A species | `Resources/data/pokemon.json` (base stats, types, `catchRate`, `baseExp`, `moves` learnset, optional `evolvesTo`/`evolveLevel`) + sprites in `Resources/Pokemon/` |
| A move | `Resources/data/moves.json` (`type`, `category`, `power`, `accuracy`, `pp`, `animation_key`, optional `effect`/`effectChance`, optional `stats` (`{"ATTACK": -1}`) with `statTarget` (`TARGET`/`SELF`) and `statChance` (default 100), optional `note` for unimplemented mechanics; a status move with no effect says "But nothing happened!") + animation in `battle_anim.json` / `TEST.json` |
| A type matchup | `Resources/data/types.json` |
| An item | `Resources/data/items.json`; new effect types need `ItemHelper` |
| An NPC / trainer | `npcs.json` (+ a `GameConfig::NPC_*` constant), place its ID in a `_props.csv`; trainer parties in `trainers.json`; its `action` must be a registered action name |
| An NPC action | a handler registered in `RegisterEngineActions` (engine) or a game module's `Register*Actions`; a test in `ActionRegistryTest` |
| A map | `_ground.csv` + `_props.csv`, `connections.txt`, `bgm_mapping.json`, `encounters.json` if it has grass |

Every name used across files (moves in learnsets, species in encounters/trainers) must exist, or it is skipped with a warning at load. `DataConsistencyTest` checks this.

---

## 5. Conventions and rules

- C++17, classes `PascalCase`, members `m_Name`, statics `s_Name`, 4-space indent. Format new and changed code with the root `.clang-format`; existing files haven't been reformatted, so don't reformat lines you aren't changing.
- Prefer moving hard-coded data into `Resources/data/*.json` over adding constants to code.
- Randomness currently uses `rand()`; don't add new kinds of RNG without a reason.
- Don't commit: `build/`, `build-*/`, `dist/`, `save_slot_*.json`, `settings.json`, editor swap files (all in `.gitignore`).
- Don't edit `PTSD/` for game features.
- Keep `README.md` in sync, including its roadmap table.
- Keep `docs/DETECTIVE_PLAN.md` current: if a phase's scope changes or an open question is decided, record it there.

---

## 6. Current state and roadmap

Verified on Windows (MinGW) with `ctest` on `phase1/foundation`: 118 tests pass. The engine parts listed in §3 work: maps and warps, flag-conditioned NPC dialogue, NPC actions, inventory, saves (with corrupt-save handling and migration), runtime resource and user-folder paths, packaging.

### Roadmap (`docs/DETECTIVE_PLAN.md`)

| Phase | Branch | Status |
| --- | --- | --- |
| 0 — Housekeeping: docs rewritten, `PokemonRIPOFF` → `RPGEngine` | `phase0/housekeeping` | done, not yet merged |
| 1 — Foundation: `GameContext`, action registry (replaces `NPCAction` enum/switch), save `version` + migrations, Windows CI | `phase1/foundation` (on top of phase 0) | done, not yet merged; Windows CI not yet run |
| 2 — `Condition` / `Effect` in JSON, `EventBus` + `triggers.json`, minimal `Casebook` | | next |
| 3 — Dialogue trees with choices (`dialogues.json`, `DialogueRunner`, dialogue screen out of `App`) | | not started |
| 4 — Clues, Notebook screen, presenting clues | | not started |
| 5 — `case.json`, `CaseEvaluator`, accusation and ending screens | | not started |
| 6 — Tiled (`.tmj`) maps with object layers for NPCs, props, warps, triggers | | not started |
| 7 — The first case (content, 3 maps, play-test) | | not started |
| 8 — Remove the Pokémon game; `engine/` vs `games/detective/` split | | not started |

Update this table when a phase starts or merges.

### Notes from phase 0

- The user folder is now `%APPDATA%\RPGEngine`; old Pokémon saves are not copied over. `MigrateLegacyUserFiles` still copies saves from the working directory (pre-user-folder builds).
- The window title is PTSD's `TITLE` constant ("Practical Tools for Simple Design", `PTSD/include/config.hpp`). Changing it means a PTSD edit or an `SDL_SetWindowTitle` call from game code; do it when the game has a name.
- `.github/workflows/ci.yml` still checks `moves.json`/`types.json`/`trainers.json` in the install; replace them with detective-game data in phase 8.
- A `build/` folder configured elsewhere (the repo used to live in `Desktop\UniHW\RPGEngine`) is rejected by CMake; configure a fresh one.

### Inherited, not planned

The Pokémon backlog (unimplemented move mechanics, stone/trade evolutions, missing species sprites, the missing `Rival Theme.mp3`) is out of scope; it goes away in phase 8. Fix only what breaks the build or tests.

### Infrastructure

- Windows Release zips are made locally (`cpack`); CI builds and tests on Windows but only packages Linux on version tags.
- Decide whether `README.pdf` belongs in git.
- Splitting `App.cpp` into per-state scenes is still worthwhile; do it as new screens (Notebook, Accusation) are added rather than as a separate rewrite.
