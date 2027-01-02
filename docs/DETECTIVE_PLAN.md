# Plan: turning RPGEngine into a detective game

Written 2026-12-11; revised the same day after an external architecture review (see
"Direction" below). RPGEngine is a copy of PokemonLikeEngine (same history up to `d023334`).
`CLAUDE.md` has the build, tests and conventions; this file says where the project is going.

## Goal

A short, complete **detective case**: the player explores a few locations, questions people,
collects clues, and accuses the culprit with evidence. No battles.

First milestone (the "vertical slice"): **one case, 3 locations, 4–5 characters, about 6 clues,
one accusation with a good and a bad ending.** Everything below serves that.

### The core loop

1. Explore maps; talk to people; examine objects.
2. Conversations and examinations reveal **clues** (added to a notebook).
3. Presenting a clue to someone, or asking about a topic, opens new dialogue and more clues.
4. When ready, **accuse**: choose a suspect and the clues that prove it.
5. The ending depends on whether the accusation is right and well supported.

## What already exists (keep it)

- **Maps:** CSV tiles and props, warps (`connections.txt`), per-map music (`Map`, `GameConfig`).
- **NPCs:** `npcs.json` with movement, line of sight, and dialogue that depends on a flag:
  ```json
  "dialogue": { "default": ["..."], "flags": [{ "condition": "met_ta1", "lines": ["..."] }] }
  ```
  `NPC::Interact` returns the first matching `lines`; `flagOnInteract` sets a flag.
- **NPC actions after dialogue:** named handlers in an `ActionRegistry` (`SET_FLAG`, `GIVE_ITEM`,
  `CHECK_ITEM`, `SHOP`, `WARP`), run on the `GameContext` and tested headlessly (phase 1).
- **Dialogue box:** `App::OpenDialogue(lines, npc)` with typed `DialogueLine`s.
- **State:** `GameContext` over `GameFlags` (story flags), inventory (General and Key Items), `SaveSystem` (3 slots, JSON).
- **Infrastructure:** googletest suite run headlessly, Linux and Windows CI, release packaging,
  `AssetNamesTest` (exact-case file names), `ResourcePaths`.

## The Pokémon game (removed in phase 2)

Battles, catching, the party and PC box, starters, wild encounters and their data were removed in
phase 2. The last version with them is the git tag `pokemon-final`.

## Direction: a game-driven engine

Decided 2026-12-11. An external review proposed turning RPGEngine into a general-purpose RPG
engine first (scenes, `GameContext`, event bus, content pipeline, game modules, editor). We take
its architecture but **let the detective case decide what gets built**: every engine piece
below is needed by the first case, and is built so that a second, different game could reuse it.

Rules that follow from this:

- **Engine vs. game.** Engine code (state, conditions/effects, events, dialogue, maps, saves,
  content loading) never names detective or Pokémon concepts. Detective rules (`Casebook`,
  `CaseEvaluator`, clues, accusation) register themselves with the engine (effects, conditions, save sections) instead of the engine knowing about them.
- **Explicit dependencies.** New code receives a `GameContext&` instead of reading globals
  (`GameFlags::Flags`, static databases) or `App`. The old globals (`GameFlags::Flags`,
  `ItemDatabase`) stay until their last user goes.
- **Content errors name the file and field** (`npcs.json: guard.dialogue: unknown dialogue
  "gaurd_intro"`), are collected at load, and fail `DataConsistencyTest`; nothing is skipped
  silently.
- **`App` shrinks as screens arrive.** Each new screen (choice dialogue, Notebook, Accusation)
  is its own class with `Update()`; `App` only switches between them. No big-bang split.

From the review, **deliberately deferred** until a measured need (the first case is 3 small
maps with a handful of NPCs): ECS, map chunking, camera culling, spatial indexes, a fixed
timestep, profiling, hot reload. (A custom editor was on this list; the owner asked for a small one on 2026-12-19,
phase 4.9.) A seeded `RandomService` replaces `rand()` when
the detective game first needs randomness. Asset caching
already exists (`ResourceManager::GetImageStore()`).

## Phases

Each phase is one branch (`phase<N>/<topic>`) and one pull request with headless tests for its
logic, a `CLAUDE.md` update, and a play-test before merging. Game rules go in plain classes with
no SDL/rendering (like the `ActionRegistry` handlers), so they can be tested; `App` only draws and reads input.
Phase 1 changed no behaviour the player can see; phase 2 removed the Pokémon game on purpose.

### Phase 0 — Housekeeping ✔
- `CLAUDE.md` and `README.md` rewritten for RPGEngine; `PokemonRIPOFF` renamed to `RPGEngine`
  (executable, CMake project, user folder, release zip, environment variables, CI).

### Phase 1 — Foundation: context, action registry, save versions ✔
Done on `phase1/foundation`. Differences from the plan below: map and position stay in
`Map`/`Player` (nothing needs them in `GameContext` yet; `Warp` goes through `ActionScreen`);
the first migration (v1 → v2) fixes old "Sword Dance" saves; action names stay the upper-case
names already in `npcs.json`.

- **`GameContext`** owns the mutable game state that new code needs: flags, inventory, money,
  current map/position, and a slot for game modules' state (`Casebook` later). `App` owns one and
  passes it down. It wraps `GameFlags` at first (same storage) so old code keeps working.
- **Action registry** replacing the `NPCAction` enum + switch + `Handle<Action>Action` trio:
  `ActionRegistry::Register("heal", handler)`; an NPC's `action` string is looked up at load
  (unknown name = content error). Existing actions are registered unchanged; Pokémon-only ones
  (`SELECT_STARTER`, `BUY_POKEMON`, `BATTLE`) from one Pokémon registration file.
  Handlers that need the screen return requests to `App`, as `NpcActionRequest` does now.
- **Save versions:** a `"version"` field in save files, and a migration step per version
  (missing field = version 1 = today's format). Module state is saved in its own section.
- **Windows CI:** a MinGW job building and running the tests, next to the Linux one.
- Tests: every old action still dispatches; unknown action names reported with file and NPC id;
  old saves load as version 1; a v1 → v2 migration round-trip.

### Phase 2 — Remove the Pokémon game ✔
Moved up from the old phase 8 (decided 2026-12-12): the Pokémon code was frozen dead weight, and
keeping it compiling slowed every engine change. Done on `phase2/remove-pokemon`; the last version
with the Pokémon game is the git tag `pokemon-final`.

- Deleted: `Pokemon`, battles (`BattleManager`, `BattleUI*`, animations), `TypeChart`, the move,
  species and trainer databases, `PokemonMenu`, `PCMenu`, `ItemHelper`, `NpcActions`, wild
  encounters, the party and PC box, their data, assets and tests.
- Kept: overworld, `Player`/`Character`, NPC movement, line of sight and walk-up (an NPC that
  spots the player now walks up and talks), dialogue, inventory, shop screen, saves.
- Items have two categories, General and Key Items; item effects (healing, balls) are gone.
- NPC actions: Pokémon ones were replaced in `npcs.json` — trainers and starters by the new
  `SET_FLAG` (sets `flagOnInteract`), healers and Pokémon shops by `NONE`. `GIVE_ITEM` with a
  flag gives only once.
- Save version 3: the migration drops the party, PC box, heal spot and Pokémon items, and moves
  Key Items to the new category number.
- Tests: save migration from a Pokémon save; every map's props layer only uses known IDs.

### Phase 3 — Scripted play-testing ✔
Done on `phase3/scripted-playtest`, as planned below except the last point (hidden window and
CI), which waits until it is needed. Scripts: `tests/play/new_game.play`, `talk_to_ta.play`,
`bag.play`. The first runs found a leftover `POKEBALLS` item category in `npcs.json` (now checked
by `DataConsistencyTest`). Debug commands also include `give ITEM [N]`.

Added 2026-12-12, before the gameplay phases, so that every later phase can be checked end to end
by an agent or CI and not only by a person at the keyboard. The headless tests stay the main
safety net for rules; scripted runs check what they can't: input, screens and their wiring.

- **One input point for game code.** `GameInput` replaces direct `Util::Input` / `Util::Time`
  calls in game code: keys held, keys pressed this frame, frame time. Normally it passes through
  to PTSD; in a scripted run it takes keys from the script and uses a fixed 1/60 s frame time.
  PTSD is not changed.
- **Play scripts** (`RPGEngine --script tests/play/<name>.play`): one command per line, counted
  in frames so a run is the same every time (fixed frame time, fixed random seed):
  `wait`, `press`, `hold`, `walk` (until the player has moved N tiles), `wait_until`,
  `expect`, `dump`, plus debug commands `flag`, `warp`, `action` to jump to the moment under
  test. Errors name the script file and line.
- **State dump.** `dump <name>` writes `<name>.json` (screen state, map, position, facing,
  dialogue text, flags, inventory, money) and `<name>.png` (the rendered frame). `expect`
  checks a value in the same JSON (`expect flags.met_ta1 true`), so a script is a test.
- A run writes into its own folder (default `playtest/<script>/`) with a temporary user folder,
  so it never touches the player's saves. The exit code is the number of failed expectations.
- Tests: script parsing and errors, the runner's key timing (press/hold/walk/wait_until) against
  a fake game, key edge detection; plus a few scripts in `tests/play/` that are run by hand
  (and later in CI) — title screen to overworld, talking to an NPC, the bag.
- Later, when needed: a hidden window and running the scripts in CI (needs a virtual display on
  Linux).

### Phase 4 — Conditions, effects and events ✔
Built on `phase4/conditions-effects`. Differences from the plan below, decided while building it:
- **One registry, `Rules`, replaces the action registry** rather than sitting on top of it:
  conditions, effects and events are all registered by name, each with a `Check` that validates
  its JSON argument at load. NPC actions are gone; an NPC's `then` is a list of effects.
- **Screen effects call `ActionScreen`** (kept from phase 1) instead of being returned as
  requests: `warp` and `shop` call `App`, and tests use a recording screen. Effects that speak
  use `say`, whose lines `App` shows after the effects run. `start_dialogue` waits for phase 5's
  dialogue trees.
- **No separate `EventBus`:** events are queued in `GameContext` (`Emit`, `TakeEvents`) and
  triggers run at the start of an overworld frame, never in the middle of a dialogue or menu, for
  up to 8 rounds of follow-up events. Events so far: `MapEntered`, `NpcTalkedTo`,
  `DialogueEnded`, `ItemObtained`, `FlagChanged`, and the Casebook's `ClueAdded`.
  `PropExamined` waits until a prop has something to examine.
- **`npcs.json` was converted, not sugared:** the old fields (`action`, `actionData`,
  `flagToShow`, `flagToHide`, `flagRequired`, the `default`/`flags` dialogue object) are now
  errors naming their replacement: `visibleIf`, `then`, and a `dialogue` list of
  `{"if", "lines"}`. One format to read and validate.
- Play scripts: `action NAME DATA` became `do EFFECTS` (JSON); `flag`, `give`, `warp` are
  shorthands for it. State dumps include `modules` (e.g. `modules.casebook.clues`).
- Demo content: `triggers.json` has a once-only message on first entering `PlayerHouse` and a
  clue added when the TA's dialogue ends; `new_game.play` and `talk_to_ta.play` check both.

The original plan:

A small, data-driven way to say *when* something happens and *what* it does:
```json
"if":   [{ "flag": "found_letter" }, { "not_flag": "accused" }, { "has_clue": "torn_letter" }],
"then": [{ "set_flag": "asked_about_letter" }, { "add_clue": "alibi_lie" }, { "warp": "Study 4 7" }]
```
- `Condition` and `Effect`, parsed from JSON into objects once at load, built on the phase 1
  registry: engine kinds (`flag`, `not_flag`, `has_item`; `set_flag`, `clear_flag`, `give_item`,
  `take_item`, `warp`, `start_dialogue`) plus kinds registered by game modules.
- **Pure effects vs. requests.** Effects that only change `GameContext` are applied directly;
  effects that need the screen (`warp`, `start_dialogue`, `end_case`) are returned as requests
  for `App`. Everything is testable headlessly.
- **Events and triggers.** A small `EventBus` with engine events (`NpcTalkedTo`, `PropExamined`,
  `ItemObtained`, `MapEntered`, `DialogueEnded`, `FlagChanged`) and `Resources/data/triggers.json`:
  `{ "on": "MapEntered", "map": "Study", "if": [...], "then": [...], "once": true }`. This is the
  review's "event-driven quest system", sized for a case: clue discoveries and scripted moments.
- **Detective module, first piece:** a minimal `Casebook` (ordered clue ids, no duplicates, own
  save section) registering `has_clue` / `add_clue`.
- The NPC `action` field becomes sugar for a one-effect `then` list.
- Tests: parsing, evaluation, unknown kinds/fields reported with file and field, requests
  returned for screen effects, triggers firing once, `Casebook` save/load round-trip.

### Phase 4.5 — Stabilise (merged)
On `phase4.5/stabilise`. Done: the audio guard, bounds-checked map reads (`MapGrid`) and the map
layers padded with `-1` (FirstRoute, StartLab, NTUT, level, HallWay12, inside, side1), the
`.PNG` paths with a test that checks asset paths in `src/`, atomic saves and corrupt-save copies,
`--hidden`, the missing-texture check on every dump, `map_edges.play`, and Linux CI running the
play scripts under `xvfb-run` with `-D_GLIBCXX_ASSERTIONS`. Still open: the crash on exit, and
the CI action updates (Node 20, UCRT64).

Added 2026-12-12 after an outside roadmap review that built and ran the game on Ubuntu. Every
defect below was confirmed against the code. They come before phase 5 because CI can't run the
play scripts until the audio crash is fixed, and later phases rely on those scripts.
One branch, `phase4.5/stabilise`:
- **Audio when there is no sound device:** `GameSettings::ApplyVolume` calls `Mix_VolumeMusic` /
  `Mix_Volume` even when SDL_mixer failed to open (a divide-by-zero crash at startup without an
  audio device, as on CI). Skip them and log once. Also fix the crash on exit (about 1 scripted run in 6 on
  Windows): PTSD's static `BGM`/`SFX` stores free audio after `Mix_Quit`; empty them before
  `Context` is destroyed.
- **Map layers of different sizes:** FirstRoute, StartLab, NTUT, level (and possibly HallWay12,
  inside) have props layers smaller or more ragged than their ground layers, and `IsWalkable`,
  `GetPropType`, `CollectItemAt` read the props layer with the ground layer's bounds. Bounds-check
  them, make both layers the same rectangle, and add a `DataConsistencyTest` check for it.
- **`.PNG` paths:** `InventoryMenu.cpp` / `ShopMenu.cpp` load `itemstorage_bg.PNG` (the file is
  `.png`), so the bag and shop have no background on Linux. Fix them, and extend `AssetNamesTest`
  to string paths in `src/`.
- **Saves:** `SaveGame` overwrites in place. Write `save_slot_N.json.tmp`, then rename it over the
  old file; return `bool` and say so on screen when saving fails. Keep a corrupt save as
  `save_slot_N.corrupt.json` instead of quietly treating the slot as empty.
- **CI:** run every `tests/play/*.play` on Linux under `xvfb-run` with `SDL_AUDIODRIVER=dummy`,
  upload `playtest/` as an artifact. Play scripts check state, not pixels (a missing texture still
  passes), so add cheap pixel checks first, such as "no magenta missing-texture squares", rather
  than full reference-image diffs, which are fragile across GPUs and Mesa. Update `ci.yml` off
  Node 20 and MSYS2 to UCRT64 in a separate commit.
- **Done when:** a fresh checkout builds, unit tests and play scripts pass in CI on Linux, a
  `-D_GLIBCXX_ASSERTIONS` build walks the map edges without aborting, and a save interrupted
  mid-write leaves the previous save intact.

Also taken from that review: decide the art source during phases 5–7, before any case map is
drawn (see the open questions); phase 8 converts one map to prove the loader and stops; phase 10
adds a small sample game in `games/sample/` to prove the engine stands alone. Deferred until a
second case needs them: an automatic solvability search, a four-way evidence model, a
`ScreenManager` rewrite, per-module save migrations.

### Phase 4.6 — Noir look, replacement art, content tools (merged; art replacement continues)
Added 2026-12-12. Three parts, plus (2026-12-13) **noir content for the test world**: every
Pokémon, battle and Poké Ball line in `npcs.json` was rewritten as a small noir prologue with the
same flag structure (gatekeepers, the axe and the tree, once-only gifts, NPCs that leave after a
flag). Battle flags became `questioned_*` / `confronted_*`, and `triggers.json` turns each into a
clue. Squirtle, Pikachu and Snorlax were removed.

Done from part 3: `--check`, `--schema` (schemas in `Resources/schemas`, referenced by the data
files), `--story-report`, `--map-text` and `docs/CONTENT.md`, all in `ContentTools`, tested.
Still proposed: the in-game developer panel and the Tiled project (phase 8).

**1. The noir look (done on `phase4.6/noir-look`).** A whole-screen colour grade from
`Resources/data/display.json`: grayscale with an S-curve, lifted blacks, a slight warm tint and
a vignette, drawn over each finished frame. The art files stay in colour and keep their sizes,
so nothing about proportions or balance changes, and the grade is a data setting (`"mode":
"none"` or `--no-grade` turns it off). Tried and rejected: baking grayscale copies of the art
(same result, twice the files) and a 4-tone palette (chairs and dark props turn to blobs).

**2. Replacement art (decided 2026-12-13): keep the current look and sizes.** Kenney *RPG
Urban* and *1-Bit* (both CC0) were tried in the engine with StartTown redrawn at the same pixel
sizes; the current art under the grade was preferred, because the game's dimensions are set
around it (16×24 characters, existing prop sizes). The art still has to become original (it is
Pokémon-derived, some of it outright Pokémon), so it is replaced **file for file at the same
size**, Pokémon-specific images first. `docs/ART.md` has the rules and the list of the 278
images in use with their sizes and maps (`tools/art_inventory.py` regenerates it). Who draws
it (self-drawn or commissioned) is open; LimeZu was dropped (not redistributable).

**3. Content tools for people and AI agents (proposed, in this order).** All of them reuse the
checks the tests already run, and print plain text so an agent can read them:
- `RPGEngine --check [DIR]`: validates all content (npcs, triggers, items, maps, display) and
  prints `file: field: problem` lines; exit code 0/1. For content authors without a compiler.
- `RPGEngine --schema DIR`: writes JSON Schemas for `npcs.json` and `triggers.json` generated
  from the `Rules` registry (every condition, effect, event and field), so VS Code autocompletes
  and underlines mistakes, and agents get the exact format. Always in step with the code.
- `RPGEngine --story-report`: for every flag, clue and item, where it is set and where it is
  read (NPC dialogue, `visibleIf`, triggers), as Markdown plus a Mermaid graph; warns about
  flags read but never set (unreachable content) and set but never read. The cheap first step
  towards "the case is solvable".
- `RPGEngine --map-text NAME`: a map as text (walls, floor, props, NPC ids, items, warps) with a
  legend, so an agent can see a map's layout and a reviewer can read a map change in a diff.
- An in-game developer panel (Dear ImGui is already in PTSD), toggled with F1 in debug builds:
  flags, clues, fired triggers, position, warp to any map, and a box that runs effect JSON.
- Phase 8 (Tiled): a Tiled project with custom property types for NPC ids, triggers and warps,
  so maps and their trigger zones are made in a GUI editor and checked by `--check`.
- `docs/CONTENT.md`: recipes for a new NPC, clue, trigger and map, written for people and
  agents alike.

### Phase 4.7 — Map preview (merged)
On `phase4.7/map-preview`. See a map without starting the game: `--map-image` and `--map-palette`
draw maps and ids as PNGs with the game's placement rules, from VS Code tasks, and `--map-view`
opens a window that redraws when the files change. Design:
`docs/superpowers/specs/2026-12-14-map-editing-design.md` (the owner's decisions are in its §11);
measurements and decisions made on the way: `docs/superpowers/plans/2026-12-14-map-preview-notes.md`.
It was improved after two people built maps with it: every warp problem shown where
it is written, the cells a big prop covers, what the game's screen shows, and warnings.

The owner is considering dropping the runtime noir grade later and drawing the art in that style
instead. The preview follows `display.json`, so it needs no change then.

### Phase 4.9 — Map editor (before 4.8)
In the map viewer, in two steps: **A**, paint ground tiles, choose a prop, place it, delete it, paint walls, undo, every
action saved at once; **B**, new maps, and forms that register new props and tiles. Both are built. Design and the owner's decisions:
`docs/superpowers/specs/2026-12-19-map-editor-design.md`. After B, no more map tools until the first
real room needs them; after that room, decide between this and Tiled (phase 8).

### Phase 4.8 — Map parity
A play-script check that compares the preview's positions, sizes, depth and walkability with the
running game on every map; then `Map`, `Prop` and `Character` use the shared placement code
(design §9). Done: `check_map all` in `tests/play/map_parity.play` found no differences on any map, first
on the old code and then on the shared code. How things are placed, sorted and blocked is now written once, in
`MapCatalog`/`MapLayout`/`DepthOrder`.

### Phase 5 — Dialogue trees with choices
- `Resources/data/dialogues.json`: nodes with lines, optional `if`, `then` effects and **choices**
  that lead to other nodes. An NPC refers to a dialogue id instead of holding its lines.
- A `DialogueRunner` (pure logic: current node, available choices, apply effects) and a choice
  menu in the dialogue box. The dialogue box moves out of `App` into its own screen class.
- Keep the old `default`/`flags` format working by converting it to a one-node tree on load.
- Tests: walking a tree, hidden choices, effects applied once.

Done (2026-12-21) as planned, with two choices: old line lists stay as they are (short lines don't need a
tree) instead of being converted, and showing a clue is a list inside the dialogue (`present`, built here,
used from phase 6) instead of a separate screen.

### Phase 6 — Clues and the notebook
- `Resources/data/clues.json`: `{ "id", "name", "description", "icon" }`; `Casebook` checks ids.
- A **Notebook** screen from the start menu (list + description).
- **Present a clue** in dialogue: a choice that opens the clue list; the dialogue reacts per clue
  (`"present": { "torn_letter": "node_id", "default": "node_id" }`).
- Examining props (desk, footprints) uses the same dialogue system.
- Tests: adding clues, no duplicates, presenting the right/wrong clue.

Done (2026-12-21). `icon` was left out of `clues.json`: there is no art for it, and the page reads well
without. What makes this game out of the engine (modules, rules, data, screens) is now one class,
`DetectiveGame`, behind the interface `GameDefinition`; phase 10 only has to move files.

### Phase 7 — The case and the accusation
- `Resources/data/case.json`: suspects, the culprit, which clues prove it, and the endings.
- `CaseEvaluator` (pure): given a suspect and chosen clues → correct / right person but weak
  evidence / wrong person.
- An **Accusation** screen (pick a suspect, then up to 3 clues) and an ending screen.
- Tests: every outcome; the data's required clues all exist in `clues.json`.

Done (2026-12-21). `AccusationScreen` shows the verdict itself, so there is no separate ending
screen. Decided: the right person without proof is sent back to look further (`"goOn": true` in
`case.json`); a wrong accusation is a bad ending that ends the game, and the last save is the way back.
Both are data. After an ending the title screen comes back.

### Phase 8 — Trigger zones (instead of maps from Tiled)

Done (2026-12-21), with a smaller scope. The map editor of phase 4.9 now does what Tiled was wanted for:
ids seen at their real size, walls, warps, new maps and new props, on the CSV maps as they are. So the
Tiled loader is **deferred, not planned**; it stays an option if the editor falls short on a real map.
What the case still needed from Tiled's object layer is built: **zones** (`Resources/data/zones.json`,
the event `ZoneEntered`), shown by the map tools and checked by `--check`. The original text follows.

- Load Tiled JSON maps (`.tmj`, orthogonal, CSV-encoded layers, external `.tsj` tilesets):
  a ground layer, a props layer, and an **object layer** for NPCs (by string id, not numeric),
  props, warps (`target_map`, `target_x`, `target_y`) and trigger zones (feeding `MapEntered`-style
  events from phase 4).
- Tiled maps replace the `GameConfig::NPC_*` constants and `connections.txt` entries for those
  maps; existing CSV maps keep loading unchanged.
- Map validation: unknown NPC/prop ids, warps to missing maps or blocked tiles, tiles outside the
  tileset; all reported with map name and object.
- A short "making a map" guide in `docs/`.
- Tests: load a small test `.tmj`, object placement, warps both ways, validation errors.

### Phase 9 — The first case (content)
- Write the case: setting, victim, 4–5 characters with motives and alibis, the clue trail.
- Build 3 maps in Tiled from the existing tiles, place characters and props, write dialogue.
- Extend `DataConsistencyTest`: every dialogue/clue/flag/trigger reference resolves, every clue
  is obtainable, the case is solvable.
- Play-test the whole case start to finish.

Done (2026-12-21), on the maps that exist instead of three new ones: **The Finals**. Monday's exam is
gone from a locked office at NTUT, the folder still sealed.

- *People:* the guard, the clerk, Bill (a student who can't afford to pass), the assistant who never goes
  home, and the professor, who wrote the exam and sells the answers. The Chief takes the accusation.
- *Places:* the campus, the exam office and classroom 12F, with the hallway between them.
- *Trail:* the seal was whole, so the folder was empty when it was sealed; the clerk, shown that, says who
  sealed it (**proof 1**). The answers are in red ink; the ink stands on the professor's desk (**proof 2**).
  The assistant breaks the professor's alibi, and Bill, shown the paper, tells what a pass costs: both help
  the player understand, neither is needed.
- *Prologue:* a case file from the table, the notebook and student card from the Chief, an axe for the
  overgrown road. The gang in the old town is a side story now, not a gate.

`RPGEngine --check` and the tests work out what a player can ever reach (`StoryReach`) and fail if a clue
can't be found or the case can't be solved. `tests/play/first_case.play` walks the whole case on foot,
with a save, a wrong accusation and the way back. The title screen is new (the old one drew one panel over
another), and a character who walks up to the player no longer skips their first words.
Still wanted: a person's play-test, and original art for the old sprites.

### Phase 10 — Engine/game split
- Split the code into an `engine/` library and a `games/detective/` folder (code + content), so
  `engine/` builds and tests without any game. Replace `rand()` with a seeded `RandomService`.
- Remaining sprites, tiles and audio: check where they came from before a public release.

Done (2026-12-21). `engine/` names no game; `games/detective/` has the clues, the notebook, the case and
the accusation; `games/sample/` is a second, tiny game (two rooms, one conversation, an axe) that shares
only the engine, so CI notices if the engine starts to need the detective. Decided: the detective's content
stays in `Resources/` at the top, where the map viewer and the VS Code tasks work on it. `RandomService`
gives the same numbers on every platform. **Still open:** the origin of the old sprites, tiles and audio
(`docs/ART.md`); they must be replaced or cleared before a public release.

### After phase 10: the editor, the story graph, drawing

Three analyses (rendering, the editor and NPCs, a story graph) were merged into one roadmap of
phases 11 to 41: friendly map creation with people, props and tiles; quest flags on NPCs edited by
picking conditions; the story as situation blocks in a timeline with branches; then faster drawing.
Each phase is one branch with tests, as before. The roadmap, the three analyses and where the work
stands are in `docs/superpowers/plans/2026-12-23-engine-plan/`.

- **Phase 11 — Editor safety** (`phase11/editor-safety`, merged 2026-12-25). A Resources folder copied by a build
  (`.copied-by-build`) refuses edits unless `--edit-copy` is given; the viewer lock records the program
  and folder, so Lost Property's viewer keeps it; `FallbackImages` lets the sample's source folder draw
  with the main game's pictures.
- **Phase 12 — The TA's clue in any order** (`phase12/ta-lockout-fix`, merged 2026-12-25). A search of every order
  of play found that a player who got the student card from the Chief first could never get the clue
  `ta_handed_over_card`: NPC 101 set `met_ta1` only when it gave the card. It now sets it either way
  (`else`), and the clue's words fit both (the plan's default fix; the new words await the owner's
  reading). The 13
  `flagOnInteract` fields on NPCs without `sight` do nothing; removing them waits for its own commit.
- **Phase 13 — Measure drawing** (`phase13/render-measure`, merged 2026-12-25): numbers and a screenshot comparison
  before any change to how the game draws. `--perf` (frame times in report.txt), `render.*` in the play-script
  state (what the map drew: NTUT draws 503 of its 4,071 objects from the landing cell), `--compare-dumps`
  (before/after dumps; the gate for every later phase that draws), and the same comparison in CI against
  `main`, for information only. Found with it: two runs of the same build differ around the player in dumps
  taken just after a walk (`exam_office`: up to 2,752 pixels), because the walk animation's frame comes from
  the real clock. The analysis had thought dumps of a standing player safe; phase 33 (the animation clock)
  makes them exact.
- **Phase 14 — Story index** (`phase14/story-index`, merged 2026-12-25). `StoryIndex` records every place a flag,
  clue, item or screen is set and read, as a `StoryRef` (`npc:101#/then/0`) that resolves to a file and a
  JSON pointer: the base for the story graph and for the editors' name lists. The story report is drawn
  from it and fixed: `flagOnInteract` counts only on NPCs with `sightRange` (6 of 19; the other 13 are
  listed under "Does nothing"), NPC `looks` and case.json (`GameDefinition::AddStoryUses`) are read, an
  NPC's dialogue tree is linked, every trigger is shown, and Mermaid labels escape quotes. `red_ink` and the
  screen `accusation` are no longer "set but never read".
- **Phase 15 — JSON edits and undo across files** (`phase15/json-journal`, merged 2026-12-25). `JsonEdit` changes an
  entry of a data file's list by id and leaves every other byte alone (checked on every entry of the three
  games' data files); `EditJournal` makes one user action one undo step over any number of whole files, all
  or none, with a backup before each file's first change. The editor's new props, tiles and warps now go
  through it, so they can be undone like cells. The NPC and story editors of the later phases write through
  the same two.
- **Phase 16 — Typed kind metadata** (`phase16/kind-metadata`, merged 2026-12-25). Every condition and effect kind
  (20) and every event (10) now says what its argument or fields are (`ArgSpec`: a name and where names
  come from, an item, a map cell, lines, a choice, a number, an object, a list), and modules list their names
  (`Rules::AddNames`: items, dialogues, screens, clues, suspects, Lost Property's people and things). The
  schemas are typed from it, so VS Code now flags `{"case_outcome": "maybe"}` or a trigger's `"value": "yes"`;
  the three games' data validate. This is what phase 18's condition picker reads. Next: phase 17, NPC names
  and New person.
- **Phase 17 — NPC names and New person** (`phase17/npc-names`, merged 2026-12-25). `npcs.json` entries may have a
  `"name"` (optional; the editor's list, hover, `--map-text` and the story report call the NPC by it). The
  editor's **+ New person...** form asks for a name, a picture from `Resources/npcs`, the facing, whether
  they walk around and their lines; the next click places them, and the new `npcs.json` entry (with a free
  id: 100-199, then 1000-1999) and the map cell are **one** undo step. Holding an NPC in the Place tool
  offers *Same person* (one more place) or *New person like this* (a copy with its own id and name).
  Selecting an NPC shows what it does, in words (looks, moves, sees, appears when, says, after talking),
  where else it stands, and what is wrong with it (fields the game doesn't read, a `flagOnInteract` that is
  never set, missing walk pictures). The rules are `NpcEditor` (pure, tested). Changing an NPC's fields in
  the editor is phase 19.
- **Phase 18 — Rule form** (`phase18/rule-form`, merged 2026-12-25). `RuleForm` (pure) shows one conditions or effects
  value as rows (kind, argument, depth; groups `all`/`any`/`not` and an effect's `if`/`then`/`else`) and
  changes it: add with the kind's default argument, change the kind (keeping the argument when it fits),
  set the argument, remove, move, wrap in `not`/`any`/`all` or `if`. Unchanged, it gives back its input to
  the byte's worth of JSON (key order kept); every one of *The Finals*' 89 rule values is also rebuilt
  through its own Add and SetArg. Its errors are the loader's words. `KindCatalog` lists the kinds for a
  place (built-ins first, then by topic) and the names each argument can take (`Rules::Names` plus names a
  tool adds, such as every flag). `RuleFormWidget::Draw` draws it with ImGui: a text box counts when it
  loses focus, so one edit is one undo step. It is first shown in phase 19's NPC panel.
- **Phase 19 — NPC inspector: quest flags on people** (`phase19/npc-inspector`, merged 2026-12-25). A selected NPC's
  **Edit this person...** opens `PersonWindow`: name, picture, facing, movement (patrol cells included),
  sight, and their conditions and effects (`visibleIf`, `then` with the quest flags it sets, each
  `dialogue[].if`, each `looks[].if`) through the rule form, with every flag the story names in the
  pickers. Each change is one `npcs.json` field written through `JsonEdit` and one undo step
  (`MapViewerModel::SetNpcField`). The toolbar's **story:** (and `--state` for screenshots) shows the map
  at a moment: the flags set by then decide who is there and how they look (`StoryState`,
  `MapPreview::Build`'s `holds`). A moment is a set of flags for now; the story graph (phase 22 on) will
  name moments. Checked: the TA's window shows his `if not_flag met_ta1 and not has_item StudentCard then
  give_item StudentCard; set_flag met_ta1`; FirstRoute's tree is there at the start and gone with
  `treeblock2_cleared`.
- **Phase 20 — Play from here** (`phase20/play-from-here`, merged 2026-12-25). Right-click a cell in the viewer:
  **Play from here** writes `mapview/play/<map>_<x>_<y>.play` (`PlayFromHere::Script`: title, New game,
  then one `do` with the story moment's flags and the warp, then `play`) and starts the same program on
  it (`ProcessLauncher`, not waited for; output in `mapview/play/run.log`). The new play-script command
  `play` ends the script and hands over: real keyboard and clock, the frame pacing and the default
  volume back, the window shown; saves stay in the run's own user folder. `PlayFromHere::Problem`
  refuses walls, solid props, people who always stand there and doors. Arriving runs the map's triggers
  (ExamOffice's once-only line shows). `tests/play/from_here.play` is the editor's script with checks
  in place of `play` (a test keeps them the same). Found on the way: Lost Property and the sample
  couldn't run on their source folders (no fonts; no pictures), only on their build copies; the game
  now takes a missing file from the folder `assets-from.txt` names, as the viewer does
  (`ResourcePaths::AssetsFrom`, `Fallback`), and Lost Property has one. The hand-over itself needs a
  person: play a few minutes from a cell.
- **Phase 21 — Editor latency** (`phase21/editor-latency`, merged 2026-12-25). From an edit to the new picture, in
  Debug on this machine, `--map-view MAP --bench 20` (a wall on one cell, then its undo, on a copy):
  NTUT 50x67 from median 242 / p95 283 ms to 40 / 45 ms; level 56x37 34 / 41; StartLab 13x13 from 77 /
  99 to 11 / 13; a 200x200 map made of NTUT tiled (44 404 sprites, a scratch copy) from 356 / 427 to
  193 / 210 ms. Both targets are met (≤ 100 ms p95 on NTUT, ≤ 250 on 200x200), so A's GPU canvas is
  not needed for the editor. How: the catalog, grade, warps and a `MapChecks::MapSet` are kept while
  the data files' **bytes** are the same (times weren't enough: two saves in one tick of the clock have
  the same time, and a test caught it); `MapPreview::ChangedPart` + `RenderPart` draw only the
  rectangle where the old and new scenes' drawing differs, and the viewer uploads only that
  (`glTexSubImage2D`); the build got cheaper (draw-order pairs judged without a set of pairs, covered
  cells counted on a grid, each image asked for once per build, the CSV read once and split without
  streams, `MapDocument` keeps its text). The picture is checked: a test draws every kind of edit, its
  undo and redo, and compares each with a whole redraw; the bench does the same at its end; every
  `--map-image` and every play-script dump is the same as before (but `exam_office/room_south`, the
  known walk-animation dump); a hidden viewer run with a partial upload and one with a whole upload
  give the same screen. The viewer now also watches an NPC's other facing pictures. Not measured:
  Release (no build tree).
- **Phase 22 — Story module** (`phase22/story-module`, merged 2026-12-25). `Resources/data/story.json` (optional,
  any game): `quests` (`main` marks the game's), `situations` with `after` (reached first), `when`
  (conditions), `ends`, `title` and `about`, and `flags`, a registry of what each flag means
  (`strictFlags` makes it complete). The engine module `Story` reaches a situation once its `after`
  are reached and its `when` holds, for good, and emits `SituationReached{situation}`; the condition
  `situation` reads it; saved as `modules.story.reached` without a save-version bump (unknown ids
  dropped). The game calls `Update` at the start of every round of events; a loaded game catches up
  without events. *The Finals* has one: 16 situations, 14 in the main quest from `case_assigned` to
  the three endings (`solved`, `not_enough`, `wrong_one`), 2 in the gang's, and its 22 flags
  described. Decided on the way: the suspects get a situation each when they become accusable
  (`bill_questioned`, `guard_questioned`, `clerk_questioned`, `professor_questioned`), beyond the
  analysis' 14; the TA's card isn't a situation (it is no step of either quest); a flag missing from
  the registry is a warning only when it is two letters from a listed one (the map names' looser
  match, a third of the letters, would call a new `questioned_guard` a typo of
  `questioned_gym_guard`), an error only with `strictFlags`; a
  situation needs nobody to react to it, so the story report never lists one as "set but never read".
  `--check` judges the outline (an unreachable main situation or end is a problem, with the `after`
  or `when` to blame; a side quest's a warning) and every trigger field that names a situation, clue
  or dialogue. Found on the way: `--check` and `--map-image` didn't follow `assets-from.txt`, so the
  sample game's source folder failed `--check` with 6 missing pictures the game itself finds; they use
  `FallbackImages` now. Checked: 499 tests; `story.play` (new game to the Chief: `case_assigned`,
  `sent_to_ntut`; a clue that waits for `on_campus`; reached stays reached); every other play script
  passes unchanged and their pictures are the same (but the known walk-animation dumps); every map
  picture the same.
- **Phase 23 — Story view** (`phase23/story-view`, merged 2026-12-25). `RPGEngine --story-view`: a read-only
  tool window that draws story.json's situations as blocks on a timeline (a lane per quest, the
  main one first; a column per step of the longest chain of `after`s), on its own `ImDrawList`
  canvas (no node-editor library). A click shows what a block waits for, its `when` in words, the
  flags and clues it reads and every place that sets, reads or clears it; each place opens in VS
  Code at its line (`vscode://` link) or is copied as `file:line:col`. Unreachable blocks carry a red
  `!` with the reason; the problems of story.json, npcs.json, triggers.json and the outline are
  listed and lead to their block. It reads the files again when one is saved. *The Finals*: 16
  blocks in 7 columns (column 3 holds the eight steps open once on campus), the gang's 2 below.
  A game without story.json gets a view derived from its data: the sample game shows `Axe` and the
  conversation `cook` leading to `helped`. Decided on the way: the derived view's blocks are
  things and conversations (not people or triggers), one lane per topic; a conversation's arrows
  go to what it sets; the derived view counts each block's setters and readers instead of
  repeating its name; positions are computed, never stored (the plan's choice), and are the same
  whatever order story.json lists its situations in (tested by shuffling). The window shares its
  set-up and screenshot code with the map viewer (`ToolWindow`). Checked: 508 tests; screenshots of
  The Finals, a selected situation, a selected flag, the sample game and Lost Property; every play
  script passes and their pictures are the same (but `exam_office/room_middle`, a known walk dump);
  the map viewer's screenshot unchanged. Not checked by a person yet: opening VS Code from the
  window, and the window reading the files again after a save.
- **Phase 24 — Studio** (`phase24/studio-shell`, merged 2026-12-25). `--map-view` became one window of docked
  panels (`EditorShell` on ImGui's docking): Map, Story (the story view as `StoryPanel`), Palette,
  Inspector, Problems and a new History (this map's steps, oldest first; a click goes back to just
  after one). The View menu opens closed panels and resets the layout, which is kept in
  `mapview/studio.ini`. Panels share an `EditorContext`; its `Reveal` shows a place of the story on
  the map (an NPC's cells in every map, a zone, a map cell, a trigger's place, whoever starts a
  conversation): the Story panel has a **map** button on each such use. Decided on the way: the
  Story panel is a tab beside the Map (revealing brings the Map forward) rather than a split, so
  both get the room; its details go under the blocks when the panel is narrow; the editor's keys
  (Ctrl+Z, Delete, Esc) are ignored while the Story panel has the keyboard; the window is titled
  "Studio: MAP"; `--select` and `--reveal` were added to `--map-view` so CI can draw both. Found
  on the way: an NPC's summary in the inspector wrapped its value a letter a line when the label
  was long (now under the label). Checked: 514 tests (the shell drawn headlessly with ImGui: front
  tabs, focus, the layout file); screenshots of the studio viewing, editing, with a prop in hand,
  the person window, the Play from here menu, a selected situation and flag, a revealed NPC, the
  sample game and Lost Property; every play script passes with the same pictures (but the known
  walk dump); the editor bench unchanged. Not checked by a person yet: dragging tabs, the layout
  kept between runs, and the keys with each panel focused.
- **Phase 25 — Story editing** (`phase25/story-edit`, merged 2026-12-25). The Story panel got an **EDIT** switch:
  a selected situation's title, quest, `ends`, about, `after` (only situations that make no circle
  are offered) and `when` (the rule form) are changed in place; **+ do something when it is
  reached** makes a `SituationReached` trigger whose `if` and `then` are rule forms too; **+
  situation** and **+ flag** are forms, a new flag with its first use (set when a situation is
  reached, or waited for in its `when`) in the same step; **Rename...** renames a flag in every
  file that names it (dialogues.json, case.json and story.json for `questioned_professor`) as one
  undo step; a situation can be taken away while nothing outside story.json names it. The rules are
  `StoryEditor` (pure: the files before and after each change), written through an `EditJournal`
  with the text each change was made from, so a file saved meanwhile is refused. Decided on the
  way: a renamed flag keeps its old names in the registry's `"was"`, and loading a save moves a flag
  set under an old name to the new one (`Story::CarryOver`), so renames need no `SAVE_VERSION`;
  `--check` reports content still using an old name. The panel has its own undo (not the map's
  History): the standalone story view needs one, and the two never touch the same step. New values
  are written the way the list's other entries write that field (story.json's short lists on one
  line, triggers' `then` over several). A build folder's copy isn't edited unless `--edit-copy`.
  Found on the way: the game's case.json uses came from the folder the game had loaded, not the one
  being indexed (`AddStoryUses` now gets the folder); a flag listed only in story.json couldn't be
  selected. Checked: 531 tests, among them the panel driven headlessly on a copy of the game (the
  rename form typed into, Enter, `--check`'s checks on the renamed copy, Ctrl+Z restoring all
  three files byte for byte, Ctrl+Y); screenshots of the edit form, each of the four forms, the
  studio and a build copy refused; every play script passes with the same pictures (but the known
  walk dump). Not checked by a person yet: editing by hand with the mouse (the rule forms' lists,
  the wrapped *about* box), and an outside save while the story view is open.
- **Phase 26 — Palette and selection** (`phase26/palette-selection`, merged 2026-12-25). The palette became four
  tabs (People, Props, Items, Tiles), each entry named as a person would (`DisplayName`: a prop
  whose comment reads like a constant, `PROP_PC`, or a file name is called by its picture, "Filing
  cabinet"), the id dimmed, and any entry can be dragged onto a cell. The Select tool selects a
  rectangle (drag over the floor, or Shift+drag); the group moves by dragging one of it or with the
  arrow keys, is deleted, copied (Ctrl+C) and put down (Ctrl+V, then a click; also into another map),
  each as one undo step (`MoveMany`, `DeleteMany`, `Copy`/`Stamp`, pure, all or nothing; walls only
  they needed go with them and stay off warps). Every key is in one table (`EditorKeys`): S, P, G,
  W, D for the tools (D for the warp tool, as W is walls; Z without Ctrl is kept for the zones tool of
  phase 29), F frames the selection; tooltips, *Help → Keys* and the guide read it. Problems are
  marked on their cells and named when pointing at one. A first-run guide of four cards opens until
  it is closed once, remembered in `mapview/studio.ini` (`[Studio][Settings]`, `EditorShell::Remember`).
  Decided on the way: a paste is refused whole when one cell is refused (it is drawn red with the
  reason), rather than putting down the part that fits; walls inside a moved rectangle are dropped on
  warp cells, as a moved prop's own walls already were. Checked: 549 tests, among them the panel
  driven by its keys without a window (select, Ctrl+C, Ctrl+V, click, Ctrl+Z: the CSV byte for byte;
  arrows, Delete, three undos; each tool's key; a drop); screenshots of Class12F with 3,3:8,6
  selected (the orange rectangle, the six things outlined, "6 things selected" as the CSV counts),
  the guide, and a warning marked on maze's unused door; every play script passes with the same
  pictures (but the known walk dump); the bench unchanged. One of 45 studio screenshot runs ended
  with a crash (exit 139) and wasn't seen again in the other 44, including the same sequence ten
  times. Not checked by a person yet: dragging from the palette, rectangle selection and paste by
  hand, the guide's buttons and its being remembered, the Keys window.
- **Phase 27 — Order-aware story search** (`phase27/story-search`, merged 2026-12-25). `StorySearch` plays the story
  from a new game on the game's own rules, in every order that can matter: talking to each NPC who is
  there (a dialogue tree along every choice and every thing that can be shown), being seen, picking up,
  walking into maps and zones, examining props, with events handled as `App` handles them. Something one
  order gets and another can never get any more is a lockout; `--check` prints it as a warning naming where
  the thing is given and the steps that lose it, from a new game. Every order of The Finals is too many
  (the first try stopped at 20,000 states after 23 s), so the search takes at once every step that changes
  nothing the order can matter for. The rules' `KindInfo` says which things those are: a read under a
  not, an `if` with an `else`, the way into a dialogue, a trigger's conditions, what can be taken away,
  and what those decide. A read that only guards giving the thing itself doesn't count (an NPC who goes away
  once talked to, a greeting said the first time), nor does a choice, a thing shown, or an `if` around all a
  plain-spoken NPC does. The Finals: 15 states, 6 order-sensitive things, about 5 s in a Debug build, and no
  lockouts, so phase 12's fix holds; with that fix taken out on a copy, the search finds it: "talk to NPC
  116 on StartLab; then talk to NPC 119 on StartLab". Where the rules can't say what an effect changes
  (Lost Property's `take_back`), every order is tried up to 1,000 states, and the warning says so and why.
  Decided on the way: the steps a warning lists are the order-sensitive ones and, of those taken at once,
  only the ones a later step read something from (so the warning is a recipe, not the whole game); a
  condition that names no thing (`case_outcome`) is taken not to change while the story is played, which
  the search checks, trying every order if it does; the search runs in `--check` only, not in the tests
  that check content. Checked: 573 tests, among them ten fixtures that each run one rule of the
  reduction both ways (the same endings and the same lockouts), and the search on The Finals (every proof
  at every end, no lockout, under 10 s) and on Lost Property (every order, capped, no lockout claimed).
- **Phase 28 — Situation scripts** (`phase28/story-scripts`, merged 2026-12-25). The story search now also finds a way
  to each situation: the first state that reaches it, with the steps it took backwards from what the
  situation reads, then each step left out that the situation is still reached without, every candidate
  played again from a new game. `StoryScript` writes the way as a play script that does what a player
  does: warps to a map (the free cell nearest a door's landing, out of every NPC's sight and zone), `talk`s
  to people and `answer`s their choices, `interact`s with items and props, steps into a line of sight or a
  zone, and `settle`s each dialogue. Those four commands are new in play scripts. **Play this situation**
  in the story view starts the game on such a script, ending in `play`. `--story-scripts DIR` writes one per
  situation, ending in checks of every module, flag, item and money the search says the game holds; CI
  runs them all. The Finals has 13 (the three endings need the accusation screen played, which the search
  doesn't do), and all pass in the game: the story's rules as the search plays them and the game agree.
  `case_assigned` is two steps (go to StartLab, take the file); `seal_explained` fourteen, out of the
  twenty-six the search took. Decided on the way: nothing is done on a map a `MapEntered` trigger waits for
  before it is entered (the search had let a player act on a map before walking in); a way through a
  dialogue reads only the thing it shows, not everything that could be shown; a command that presses a key
  ends a frame after letting it go (two `answer`s in a row lost the second press otherwise). The search
  takes about 2 s in a Debug build with the ways. Checked: 585 tests, the 13 scripts in the game,
  and every earlier play script.

- **Phase 29 — Zones tool** (`phase29/zones-tool`, merged 2026-12-25). The map editor's **Zones** tool (key Z, which
  phase 26 kept free for it) makes zones by dragging over cells, selects one by a click, resizes it by its
  edges and corners and moves it by its inside or the arrow keys, and deletes it. The Inspector renames it,
  and the triggers that wait for it (`ZoneEntered` with its `"zone"`) are renamed in the same step, so no
  trigger is left naming a zone that is gone; deleting a zone only names those triggers, as `--check` will.
  The rules are the pure `ZoneEditor`; zones.json is written through `JsonEdit` (a new zone on one line, as
  The Finals writes them; a game's first zones.json is made), one undo step each through the journal. Any
  edit of the props layer that takes away what a `PropExamined` trigger waits at by x and y now says so in
  the status line. `--tool NAME` draws a tool in a screenshot. Decided on the way: the Z key, as reserved;
  a rename carries its triggers (the plan had only warned: with `JsonEdit::ReplaceString` the change is as
  safe as the flag rename of phase 25); a click on the floor makes a zone of one cell, or lets the selected
  one go; removing a list's only entry with `JsonEdit` leaves `[` and the closing line (it left an indented
  blank line). Checked: 594 tests, the studio drawn with the tool on Class12F (`back_of_the_class` selected,
  "used by 1 trigger: ink_on_the_floor"), and every play script.

- **Phase 30 — PTSD hot path** (`phase30/ptsd-hot-path`, merged 2026-12-25). The only phase that changes PTSD. Each
  draw no longer asks the driver for `u_UVRect`'s location (looked up once, when the program is made), no
  longer validates the program (once, in debug builds only), and no longer asks the texture unit limit
  (once); GL debug output, synchronous, is on only with `PTSD_GL_DEBUG` set. The renderer draws only what is
  visible and has a drawable (an invisible object's children still are), back to front with a stable sort;
  `RemoveChildren` takes many in one pass, and `LastFrame()` counts what it went through and drew (a play
  script's `render.drawCalls`; `render_counts.play` expects 134 in the house and 504 at NTUT). NTUT went from
  about 10 ms a frame (p50; mean 12) to about 4.2 ms (mean 4.9), the same scene timed three times each with
  `--perf`. Decided on the way: of two objects with the same z, **the one added last stays on top** (drawn
  first, since the depth test keeps the first fragment at a depth), as the map preview's painter's order
  does. The heap left ties in no defined order; drawing the first added on top instead changed the title
  screen and an NPC's overlap, so the last added on top is the order the old pictures had. The dumps differ
  from phase 29's only in one-pixel seams where two ground tiles of the same z touch (each difference a line
  one pixel wide; which tile's edge shows there was the heap's choice), and two runs of the new build give
  the same 49 dumps. The local PTSD changes, earlier ones included, are now listed in `CLAUDE.md` §3.
  Checked: 598 tests (`RendererTest`: back to front, ties, invisible parents, removal), every play script,
  Lost Property and the sample game, and the studio drawn.

- **Phase 31 — Load and memory** (`phase31/load-memory`, merged 2026-12-25). `Map::ClearMap` takes a map's objects out
  of the renderer in one pass (phase 30's `RemoveChildren`): one by one, each went over the whole list
  again. Props take their images from the image store, one `Util::Image` and texture per file as tiles do
  (NTUT's 390 props made 488 textures at each load; they now share 48), which holds because nothing
  changes a prop's image in place. The water animation is made the first time a map has water and kept for
  the next maps (its frame set back to 0, as a new one started); a map without water makes none (it made
  seven textures at every load). `NPC::FileExists` keeps each answer (each NPC's four directions asked for
  three files at every load), and a missing NPC picture is logged once. Measured in Debug on this machine,
  20 NTUT ↔ StartLab round trips less a StartLab loop, three runs each: **222-248 ms per round trip before,
  27-56 ms after**; three round trips to a 40,000-tile map (the stress copy of phase 13): **53.9 s before,
  1.0-1.5 s after**, startup included. `load_cycle.play` checks that after twenty round trips NTUT holds as
  many objects (`render.sceneObjects`, new: everything in the renderer) and draws as many as the first
  time, and its two dumps are the same picture. Checked: 598 tests, every play script (the dumps are phase
  30's, but for the walk frame that varies between runs in exam_office's room_south), Lost Property and the
  sample game.

- **Phase 32 — Cull NPCs and items** (`phase32/cull-npcs`, merged 2026-12-25). `ViewCull` (pure) is the window and the
  test of what is near it, with the margins that were in `Map.cpp` and `MapLayout.hpp`; tiles, props and
  the car are culled as before (by their centre: `CentreOnlyIsTheOldTileTest` checks it is the same test),
  and now NPCs and items too, by their size, after the NPCs have moved in the frame (movement comes before
  `Map::Update`, so the cull is never a frame late). An NPC is drawn while it is there and in view
  (`NPC::SetInView`, `ApplyVisibility`; the second, redundant visibility block in `NPC::Update` went). No
  logic reads visibility (talking, walking, sight and the parity check use `IsActive` and positions), so an
  NPC off the screen still walks and sees; its walk cycle only advances while drawn, as PTSD's animations
  do. On the stress copy of NTUT with 1,000 NPCs (phase 13's), standing at the gate, three interleaved runs
  each with `--perf`: **p50 14.0-14.3 ms a frame before, 6.9-7.4 after** (the same 1,000 hidden by their
  `visibleIf`: 5.0-6.0), drawing 81 NPCs instead of 1,010 (1,503 draw calls → 574). `culling.play` counts
  the NPCs drawn at the NTUT gate (3 of 10), 15 cells away (0) and back (3); its dumps are the same as the
  phase 31 build's (two runs of that build differ in the player's walk frame, one of them matches). NTUT's
  counts in `render_counts.play` and `load_cycle.play` changed with it (7 fewer NPCs drawn). Checked: 605
  tests (`ViewCullTest`, two `NpcLifetimeTest`s: culling never shows an NPC that isn't there), every play
  script (dumps as phase 31's but for the known walk frames), Lost Property and the sample game (their dumps
  identical).

- **Phase 33 — Animation clock** (`phase33/anim-clock`, merged 2026-12-25). `SpriteAnimation` replaces PTSD's
  `Util::Animation` in the engine (NPCs, the player's walk and run, the car, the water): a `Core::Drawable`
  whose frames are the image store's and whose `AnimationClock` (pure) is advanced by `Character::Update`
  with `GameInput::DeltaMs`, and by `Map::Update` for the water, never while drawing. The clock does what
  RPGEngine's two PTSD fixes did (the time left over is kept, also across a pause; past the last frame, the
  first at once). In a scripted run the frame time is 1000/60 ms, so the walk cycle changes frame on the
  same frames every run: exam_office's walking dumps, which differed between runs of one build, are now the
  same in three runs, and `walk_frames.play` (a step right, up, a run left, standing) is run twice in CI and
  compared. The water used a fixed 16.666 ms a frame, so it ran too fast above 60 frames a second; on the
  game's frame time it switches on the same frames in a scripted run as before (frame 31, then every 30;
  the dumps with water are unchanged). NPCs drawn alike now share their textures: the stress map's 1,000
  NPCs load in **146-174 ms instead of 2.4-2.6 s** (the longest frame with `--perf`, three interleaved runs
  each). Decided on the way: the car dumps of the plan are left out, the car having one frame; a
  `walk_frames` dump catches the cycle's second frame (`hold Right 12`), not the first, which is the
  standing picture. The dumps changed from phase 32's only in the player's sprite in dumps taken just after
  a walk (its frame came from the real clock). Checked: 612 tests (`SpriteAnimationTest`: seven clock
  tests, including the frames a 60 Hz run changes on), every play script, Lost Property and the sample game
  (dumps identical).
- **Phase 34 — Non-programmer pack** (`phase34/novice-pack`, merged 2026-12-25). A person's look from any pictures:
  **Import pictures...** in the People tab and the New person form, or PNG files and folders dropped on the
  studio, opens a form listing each picture with its facing and step guessed from the file's name
  (`SpriteImport::Guess`: "front", "back", "west", "up 2"...), a name for the look taken from the words the
  files share, and what each becomes (`npcs/Janitor_Left.png`); one undo step takes the copies away again.
  It refuses what would break in the game: two pictures for one place, a step without its standing picture,
  no down picture, a picture it can't draw, and a name that differs from pictures already there only in
  upper and lower case (the game finds `Janitor_Down.png` on Windows but not on Linux). **View > Simple
  mode** hides ids, file paths, `999`s, JSON paths and VS Code links, and says problems in words
  (`FriendlyErrors`): "Janitor: after talking, step 1, "give item": there is no item called "Nothing": add it
  to the items first, or choose one that is there" for
  `npcs.json: NPC 17: then[0]: give_item: unknown item "Nothing" (not in items.json)`, "The door at 42,33 on NTUT leads nowhere"
  for the door warning. Decided on the way: simple mode is a switch (off by default, remembered), not a
  second editor; `--check` keeps the exact words, which programmers and CI read. Checked: 624 tests, every
  play script (dumps identical to phase 33's), Lost Property and the sample game; the pictures form and
  simple mode in screenshots (`--import`, `--simple`).
- **Phase 35 — Dialogue canvas** (`phase35/dialogue-canvas`, merged 2026-12-25). A conversation of `dialogues.json`
  opens on the Story panel's canvas (`--select dialogue:ID`, the toolbar's list, or **open** beside a use
  inside one): a box per node and a start box, arrows for the start, `goto`, choices (their words on the
  arrow) and `present` (dashed, the thing shown), laid out by `StoryLayout`; the start box sorts first,
  so the loops back to a hub are the arrows left out and drawn round below. `DialogueGraph` reads a tree
  as written; `DialogueEditor` (pure, through `JsonEdit`) renames a node with every arrow to it in one
  step, changes lines, effects, `goto`, choices (words, target, `if`, `then`, order) and `present`
  (`default` first and last; other things only the game's names), the start's entries, adds a node
  linked in the same step and takes one away once nothing leads to it. An arrow to no node is refused
  with the reason; leaving a node unreached is allowed and warned (`--check` still calls it an error).
  Decided on the way: `DialogueGraph` and `DialogueEditor` share one header; a choice that ends the
  conversation has no arrow (its box gets a gold edge instead of an "end" box); a new start entry goes
  before the last, which stays the fallback; a new node is written as the file's other nodes are only
  when the file is pretty-printed (`JsonEdit::SetMember` writes a new member over several lines). Checked:
  633 tests (`DialogueEditorTest`: 8, every tree of the three games renamed node by node and back to
  the same bytes; `StoryPanelTest`: the node form, Enter, Ctrl+Z), `--check`, every play script (dumps
  the same), Lost Property and the sample game; screenshots of exam_clerk on the canvas, a node's form
  and the new-node form.

- **Phase 36 — Batched map renderer** (`phase36/batched-renderer`, merged 2026-12-25). The map and the player leave
  PTSD's renderer: `Map` keeps what it draws in `DrawOrder()`, and `MapRenderer` draws it before PTSD's
  renderer draws the screens over it. `MapDrawList` (pure) orders the sprites as PTSD did (z, then the
  last added first) and makes each model matrix as `GameObject::Draw` does, to the bit (without a turn
  it writes glm's products out: building PTSD's projection for every sprite was most of the frame);
  `SpriteBatch` packs each picture onto a 2048x2048 page the first time it is drawn (`TextureAtlas`:
  shelves, a 1-pixel border) and draws runs of one page with one instanced call, reading texels with
  `texelFetch`. The first build differed on thousands of pixels in the dumps, always along a texel row
  where a picture's edge falls on a pixel's centre (every row of a picture of odd height): a copy of
  PTSD's shader that wrote the coordinate's bits into the dump showed that the GPU's texture unit (an
  Intel Iris Xe) cuts the coordinate to 22 bits after the point before it takes floor(u x size). That
  rule fit all 61,772 such pixels, and `TextureAtlas::TexelAt` and the shader use it. The plan's
  `Camera` adding one offset when drawing changed 7,600 to 9,100 pixels after a walk (the old code
  rounds every object's position at every step), so the map's things still move with each step, as
  before, and `Camera` holds the offset `Map::Placed` takes out and PTSD's projection. Items take their z
  from `items.json` (`zIndex`, 0.1 if missing), in `MapCatalog` and `Item` alike. Result: **every dump of
  every play script is the same, pixel for pixel, as the phase 33 build's** (the gate allowed 200 pixels
  a dump), and the stress maps' dumps too. NTUT draws in **1 draw call instead of 496** (house 1 instead
  of 134; `render_counts.play` and `load_cycle.play` updated); three interleaved runs each, standing,
  Debug: NTUT **p50 3.4-4.3 ms a frame before, 0.93-1.00 after**; NTUT with 1,000 NPCs 4.5-4.8 → 1.5-1.8;
  the 40,000-tile map 9.6-10.3 → 4.5-5.2 (the title page alone takes about 1.1). `render.mapDrawCalls`
  and `batched_map.play` are new. Checked: 648 tests (`TextureAtlasTest`, `CameraTest`, `MapDrawListTest`,
  `MapCatalogTest.ItemZFromItemsJson`), every play script, Lost Property and the sample game.
- **Phase 37 — Static ground** (`phase37/static-ground`, merged 2026-12-25). The ground tiles stop being objects the
  map moves, culls and sorts every frame: `MapGroundMesh` (pure) is made once a load and `MapRenderer`
  uploads it once to a buffer of its own (`SpriteBatch::SetGround`), drawn by a second shader. The plan's
  "one offset when drawing" can't keep the pixels (phase 36 measured 7,600-9,100 other pixels after a
  walk), so the mesh keeps the floats instead: every tile that starts at one x gets the same steps, so the
  mesh keeps one x a column of tiles and one y a row and adds each step to those, and the shader reads
  them from a buffer texture each frame (a few hundred floats). Each z-group of the ground takes the
  tiles' place in the frame's order as one sprite, so it still comes out between what is under and over
  it; culling takes whole columns and rows, and a call draws the rows near the window (the rest of a row
  is off the screen). The water's frame comes from a uniform. Draw calls went up where something stands
  between two ground groups: NTUT 1 → 4 (ground at z 0, two props at 0.1 that must be drawn before the
  0.1 tiles to stay on top, ground at 0.1, the rest), still within phase 36's target of 4. Result: **every
  dump of every play script and of the stress maps is the same, pixel for pixel, as phase 36's**, and so
  is the tile-by-tile path kept for a ground whose pictures span two atlas pages (forced once and
  checked). Three interleaved runs each, Debug, other builds running: BIG200 standing **p50 7.4-9.1 ms →
  0.69-0.74** (p95 9.9-12.0 → 1.1-1.4; the plan's 50.7 was measured before phases 30-36), walking
  5.8-8.7 → 0.78-0.92; BIG100 2.3-2.5 → 0.63-0.77; NTUT 1.2-1.5 → 0.78-0.91. Checked: 652 tests
  (`MapGroundMeshTest`: places after a walk to the bit, water, empty cells, culling as tile by tile), every
  play script (`static_ground.play` is new; `render_counts`, `load_cycle` and `batched_map` count the new
  calls), Lost Property and the sample game.

- **Phase 38 — Pacing and window** (`phase38/pacing-window`, merged 2026-12-25). `App::Update` is split into
  `App::Step` (one fixed 1/60 s step: input, states, triggers, NPCs, `Map::Update`) and `App::Draw`
  (the renderer). Real play runs as many steps a frame as real time asks for (`FramePacer`, pure: an
  accumulator, vsync jitter of up to 0.5 ms snapped to whole steps, at most 5 catch-up steps, the rest
  dropped) with vsync on (swap interval 1, else adaptive, else the old 1/60 s wait), then draws once: the
  owner's default "fixed timestep at 60 Hz plus vsync". `StepInput` (pure) keeps each key press until
  the first step that runs uses it, so a press in a frame that ran no step (every other frame on a 144 Hz
  screen) is not lost, and one press never acts in two catch-up steps; `DeltaMs` is the fixed step;
  an exit is kept. Scripted runs are unchanged: one step and one picture a frame, no waiting. On this
  laptop's 144 Hz screen the real loop ran 120 frames to 49 steps, as it should (60 steps a second).
  The window is resizable and DPI aware, can be fullscreen at the desktop's resolution, and `--window
  WxH` sizes it for a run; the game still draws a 1280x720 picture (`ScreenTarget`), which is scaled
  into the window with black bars (`PresentRect`: "fit", the default, or "integer"). Decided on the way:
  (1) **the picture is drawn in the window's own back buffer** while the window is at least 1280x720,
  and copied out to be scaled: drawing it into a framebuffer object, as the design said, changed every
  dump on the Intel driver (15% of pixels by 1, a few hundred tile-edge pixels by up to 51); only a
  window smaller than 1280x720 draws into the framebuffer object; (2) **"fit" is the default scale**, not
  whole steps: whole steps put a small 1280x720 box in the middle of a fullscreen 1080p screen, while the
  art (16-px sprites drawn at 4x) stays even at 1.25x and 1.5x; "integer" is one setting away; (3) the
  grade still copies the frame (`glCopyTexSubImage2D`) rather than reading a framebuffer's texture. The
  display settings are settings.json's `"display"` (`fullscreen`, `vsync`, `scale`, `width`, `height`;
  additive, no migration), the Settings screen's new rows (Fullscreen, Vsync, Picture) and F11; a size
  the player gives the window is kept. Checked: 669 tests (`FramePacerTest`, `StepInputTest` with
  `KeyDownCarriedOverZeroStepFrame`, `PresentRectTest`, `CommandLineTest.WindowSize*`,
  `GameSettingsTest.Display*`: 17), every play script with the dumps of the build before (all but
  `first_case`'s `title_settings`, the Settings screen with its three new rows), and every play script
  at `--window 1920x1080` against the 1280x720 run, `--max-pixels 0`: SAME (61 dumps); the scaled
  window itself was read back at 1600x1000 and 800x600 once to see the bars. `load_cycle.play` counts 3
  more scene objects (the hidden rows). The feel at 60, 120 and 144 Hz, resizing, fullscreen and vsync
  need a person.
- **Phase 39 — Developer overlay** (`phase39/dev-overlay`, merged 2026-12-25; built beside phase 38, then rebased onto it).
  `DevOverlay` is a list of ImGui panes drawn over the running game: `AddPane(name, fn(DevContext&))`,
  in the order added, each with an optional `when` (the game state pane waits for a game). `main` hosts it
  at one marked spot, after `Playtest::EndFrame`, the grade and phase 38's scaling, before the frame is shown, so it never
  appears in a dump: every play script run with `--overlay` gives dumps identical to a run without it (62 of
  62), and as phase 34's. It is off in scripted runs unless `--overlay`; in a real game F1 shows and hides it
  in Debug builds, `--overlay` shows it in any build. The engine's panes: frame times (mean, p95 and max of
  the last 120 frames, the whole frame and the game's own updating and drawing, with a graph), drawing (the
  `render` counts play scripts read), the game's state (money, items, flags set and cleared, each module's
  save section) and the last 40 events with their frames (`GameContext::KeepRecent`, a log off by default,
  so the story search doesn't pay for it). Input: while it is shown an SDL event watch gives ImGui the events
  PTSD keeps for the game, so it knows where the mouse is; PTSD already gives it the others (with the mouse
  over a pane the game gets no keys); its window takes no keyboard navigation, and while a widget has the
  keyboard `GameInput::SetKeysTaken` holds the real keys back from the game. Decided on the way: the design's
  `ActionScreen&` and `RenderStats&` became the `PlaytestHost&` (its `Snapshot` has the render counts, its
  `Do` runs effects as a script's `do`) and `DevStats` (the frame times); `--overlay-shot FILE` saves the
  last frame of a scripted run with the overlay, outside the dumps, to see it. It costs about 0.5-2 ms a
  frame in a Debug build while shown (`culling.play --perf`), nothing while hidden or off. Checked: 672
  tests (`DevOverlayTest`: panes in order, off in scripts unless asked, what the panes say), every play
  script and `overlay.play`, Lost Property and the sample game (its dumps the same with `--overlay`).
- **Phase 40 — Story pane** (`phase40/story-pane`, merged 2026-12-25, on phase 39). The overlay's **Story** pane, added
  by the engine and shown when the game has a story.json, is drawn from `StoryStatusNow(story, rules, game)`
  (pure): the situations reached, those that could come next (every `after` reached) with each condition of
  their `when` that still fails and each that holds, in the rule form's words ("still missing: flag
  questioned_exam_clerk"), and those still waiting for other situations. By each, **set up** puts the game
  where the story search's way to it ends: the first press runs the search with ways in the game's process
  (about 2 s in a Debug build, once; the frame waits), then `StoryStatusTools::SetUp` replaces the flags,
  items, money and every module's section with the way's and catches the story up, without events. Decided
  on the way: the plan's "buttons that call `App::Do`" became this save-like set-up, because engine effects
  can't set a module (clues found, once-only triggers fired, situations reached), and setting the flags with
  effects would fire triggers the way already fired; the player stays where they stand (the way's warps are
  not replayed: Play this situation does that). `--overlay-pane NAME` opens the overlay with only that pane
  unfolded, to see the Story pane in an `--overlay-shot`. Checked: 674 tests (`StoryTest.
  StatusExplainsWhatIsMissing` on The Finals, and `SetUpPutsTheGameWhereTheWayEnds`: the way to
  `seal_explained` set up on a game with a stray flag), a set-up pressed in a running game (a one-off build
  that pressed it from a script: `case_assigned` reached, its 2 steps' flags held), every play script (dumps
  SAME with and without `--overlay`), Lost Property and the sample game.
- **Phase 41 — Lights and particles** (`phase41/lights-particles`, merged 2026-12-25, on phase 40; built beside phase 37,
  then rebased onto it). `display.json` gets `"lighting"` (`mode`, `ambient`, `color`, `maps`: which maps are lit,
  each with its own ambient if it wants; none or `"off"` changes nothing) and a prop in `props.json` a `"light"`
  (`radius` in cells, `color`, `intensity`, `flicker`, `at`) and `"particles"` (`kind` smoke or dust, `rate`,
  `area`, `color`), all parsed with errors that name the field (`Lighting`, `LightSource`, `ParticleSettings`;
  the props' fields by `MapCatalog`) and checked by `--check` (a map in `lighting.maps` must exist). The maths
  is one pure place, `LightMaths` (falloff (1 - (d/r)^2)^2, a hashed flicker on the game's time, the light map
  at a point, the 8-bit multiply), used by the game's `MapEffectsPass` (GL: after the map batch, before the
  screens, so menus and dialogue are never darkened and the grade comes after; the light map drawn by a shader
  into a framebuffer of the virtual screen's size, then multiplied over the frame) and by the preview
  (`MapRender` multiplies the art layer before the grade), so `--map-image`, the viewer and the studio show lit
  maps; a moved light redraws only its circle. `ParticleSystem` is pure, stepped with the game's frame time and
  seeded once from `GameContext::Random()` when a map with emitters loads, drawn as squares on whole pixels
  before the light map. Decided on the way: the light map is computed per pixel in one shader with the lights
  as uniforms (at most 64 on screen) rather than as additive quads at a quarter of the size, so the game and
  the preview do exactly the same sum (only the 8-bit rounding differs); particles are drawn by the effects
  pass, not the batch, so phase 37's changes to `MapRenderer`/`SpriteBatch` don't meet these; the preview
  doesn't draw particles (they move). The Finals lights only woodB1, the gang's cellar (ambient 0.3, cold
  blue, the lamp post with a light, dust from an invisible prop 510); the lamp posts on NTUT stay as they were,
  since NTUT isn't lit. Checked: 680 tests (`ColorGradeTest.LightingParse`, `MapCatalogTest.
  LightFieldErrorsNameField`, `LightingTest.LightMapAtAPixelIsAmbientPlusFalloffAtMostOne`,
  `ParticleSystemTest.SameSeedSamePositions` and `.SettingsErrorsNameTheField`,
  `MapRenderTest.LightsOnALitMapAndPartsRedrawnExactly`), `--check` 9 warnings, every play script with all 68
  earlier dumps SAME, `lights.play`'s four dumps the same in two runs, Lost Property and the sample game.

**Decided by the owner, 2026-12-23** (the questions after phase 16):

1. **The editor may add `npcs.json` entries and an optional `"name"` field**; an interface to create NPCs
   is needed (phase 17). This overturns the map-editor spec's "no new NPCs".
2. **The TA clue's new wording (phase 12) is approved.**
3. **Anyone who uses the engine authors stories**, through the editor's interface or by editing the JSON
   by hand. So: the JSON stays the one truth, and the editor writes it through `JsonEdit` (hand edits and
   editor edits never fight); the interface must be complete without JSON, so phases 34 (non-programmer
   pack) and 35 (dialogue canvas) join the core; nothing the interface asks for becomes required in the
   JSON (`name` is optional in `npcs.json` but the New person form asks for one; declaring flags stays an
   option, not the default). These last two are the implementer's calls, for the owner to correct.

### After phase 41: a better engine to make games with (decided 2026-12-26)

The owner asked for an evaluation of the engine for making 2D RPG-like games, by people and by agents, and then for
one order of work. Four evaluators (genre, newcomer, agent, C++ programmer) tried it out and agreed on this:

| Phase | What | Why there |
| --- | --- | --- |
| 42: the tools tell the truth | `--check`, the play scripts and the studio never pass broken content or crash on it (`docs/superpowers/plans/2026-12-26-phase42-honest-tools.md`) | Every later phase is judged by these tools |
| 43: the game behaves | The world stops under menus and dialogue, sight stops at walls, a warp ends a walk-up and changes the music, a shop can always be closed | Exported games would carry these faults |
| 44: the front door | `game.json` (a game without C++), a start screen with New game, Open and Play, Export; each button is also a command. Done as RPGEngine Studio, merged 2026-12-31 | Nobody new could start |
| 45: endings and choices | An ending in `story.json` with pages that ask what the player chose, the effect that shows it, and forms for all of it: its words, what leads to it, an answer remembered with a tick, a first conversation (`docs/superpowers/plans/2027-01-02-phase45-endings.md`). Choices stay flags: no other mechanism | A game made in the Studio couldn't end |
| then | The rest of "when this happens" in the studio, in plain words with the real names beside them; then a trial with three people who don't program | The core of an RPG can't be made without JSON |
| then | Numbers in the rules, and effects that take time (wait, move, face, fade) as an ordered list of steps | Most second games need them |

Agreed on the way: no scripting language; a kind's plain words stand beside its real name, never instead of it; the story
search has a limit and never says OK when it stopped. In phase 43 the obvious fix for the menus (switching on `Map`'s pause)
is not enough: `Prop::Update` also sets the depth a prop is drawn at, so the chairs in ExamOffice come out under the desks,
and only the picture comparison shows it.

Before anything is released: the Microsoft font (`Fonts/micross.ttf`), the Pokémon art and the music without a known source
are replaced, and the licences are written down. The GitHub repository is private until then (since 2026-12-26). The
history holds those files too, so a public release starts from a clean copy.

**For the owner to decide before phase 44:** the Direction above says to build only what the detective case needs. Phases 42
and 43 fit it; a front door for other people's games goes beyond it. **Decided 2026-12-29:** widened. The owner chose a
separate program, RPGEngine Studio (`docs/superpowers/specs/2026-12-29-phase44-front-door-design.md`).

## Open questions (all decided except the art)

Setting and art decide clue icons and which maps can be reused, so settle these before the
Notebook screen is built.

- Setting and tone: **decided: a campus mystery in noir**, on the current maps.
- Art: the current sprites are FireRed-style, so they are replaced (see phase 4.6 for candidates). Which source?
- A wrong accusation: **decided: a bad ending; the last save is the way back**. Weak proof goes on.
- Any pressure (time of day, limited questioning): **decided: none in the first case**.

## Starting a new session

Open Claude Code in this folder (`C:\Users\aaasw\Desktop\RPGEngine`) and say, for example:
> Read docs/DETECTIVE_PLAN.md and CLAUDE.md, then start phase 4.5 (stabilise).

Build and test as in `CLAUDE.md` (`cmake --build build -j4`, `ctest --test-dir build/tests`).
`PTSD/lib/` dependencies are already downloaded. If CMake rejects `build/` because it was
configured in another folder, configure a fresh one.
