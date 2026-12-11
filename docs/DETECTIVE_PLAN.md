# Plan: turning RPGEngine into a detective game

Written 2026-12-11. RPGEngine is a copy of PokemonLikeEngine (same history, commit `d023334`),
so `CLAUDE.md` still describes the Pokémon game. Read it for the build, tests and conventions;
read this file for where the project is going.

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
- **NPC actions after dialogue:** a fixed `NPCAction` enum (`HEAL`, `SHOP`, `GIVE_ITEM`, `WARP`, …).
  `App::RunNpcAction` calls one `Handle<Action>Action` each (`src/AppDialogue.cpp`); the rules
  that don't need the screen live in `NpcActions` and are tested headlessly.
- **Dialogue box:** `App::OpenDialogue(lines, npc)` with typed `DialogueLine`s.
- **State:** `GameFlags` (story flags), inventory (with `KEY_ITEMS`), `SaveSystem` (3 slots, JSON).
- **Infrastructure:** googletest suite run headlessly (85 tests), Linux CI, release packaging,
  `AssetNamesTest` (exact-case file names), `ResourcePaths`.

## What's Pokémon-specific (remove later, not first)

`Pokemon`, `BattleManager`, `BattleUI*`, `TypeChart`, `MoveDatabase`, `PokemonDatabase`,
`TrainerDatabase`, catching, PC box, starters, wild encounters, `PokemonMenu`, `NpcActions`'
Pokémon sale. Keep them compiling until phase 6 so the tests stay green while the new systems
are built; nothing in phases 1–5 should depend on them.

## Phases

Each phase is one branch and one pull request with headless tests for its logic, a `CLAUDE.md`
update, and a play-test before merging. Game rules go in plain classes with no SDL/rendering
(like `NpcActions`), so they can be tested; `App` only draws and reads input.

### Phase 0 — Housekeeping (small)
- Rewrite `CLAUDE.md` and `README.md` for RPGEngine: the goal above, this plan, what's
  still Pokémon code.
- Rename the executable and CMake project (`PokemonRIPOFF` → e.g. `RPGEngine`), the user-data
  folder name in `ResourcePaths` and the release zip name.
- Make sure CI runs on the new repository.

### Phase 1 — Conditions and effects (the foundation)
A small, data-driven way to say *when* something happens and *what* it does, in JSON:
```json
"if":   [{ "flag": "found_letter" }, { "not_flag": "accused" }, { "has_clue": "torn_letter" }],
"then": [{ "set_flag": "asked_about_letter" }, { "add_clue": "alibi_lie" }, { "warp": "Study 4 7" }]
```
- `Condition` (flag set / not set, has item, has clue) and `Effect` (set/clear flag, give/take
  item, add clue, warp, start dialogue, end the case) with JSON parsing and evaluation.
- The existing NPC actions become effects; keep the old `action` field working by translating it.
- **Pure effects vs. requests.** Effects that only change state (flags, items, clues) are applied
  directly by the pure code. Effects that need the screen (`warp`, `start_dialogue`, `end_case`)
  are returned as requests for `App` to carry out, like `NpcActionRequest` today. That keeps all
  of `Effect` testable headlessly.
- **A `GameState` interface** (flags, inventory, clues) is passed to `Condition`/`Effect` instead
  of them reading globals or `App`, so tests can build one in a few lines.
- **A minimal `Casebook`** (ordered clue ids, no duplicates, saved in the save file) is built here,
  because `has_clue`/`add_clue` need it. Phase 3 adds `clues.json` and the Notebook screen on top.
- Tests: parsing, evaluation, unknown names rejected with a clear error, requests returned for
  screen effects, `Casebook` save/load round-trip.

### Phase 2 — Dialogue trees with choices
- `Resources/data/dialogues.json`: nodes with lines, optional `if`, `then` effects and **choices**
  that lead to other nodes. An NPC refers to a dialogue id instead of holding its lines.
- A `DialogueRunner` (pure logic: current node, available choices, apply effects) and a choice
  menu in the dialogue box.
- Keep the old `default`/`flags` format working by converting it to a one-node tree on load.
- Tests: walking a tree, hidden choices, effects applied once.

### Phase 3 — Clues and the notebook
- `Resources/data/clues.json`: `{ "id", "name", "description", "icon" }`.
- `Casebook` (from phase 1) checks clue ids against `clues.json`.
- A **Notebook** screen from the start menu (list + description).
- **Present a clue** in dialogue: a choice that opens the clue list; the dialogue reacts per clue
  (`"present": { "torn_letter": "node_id", "default": "node_id" }`).
- Examining props (desk, footprints) uses the same dialogue system.
- Tests: adding clues, no duplicates, save/load round-trip, presenting the right/wrong clue.

### Phase 4 — The case and the accusation
- `Resources/data/case.json`: suspects, the culprit, which clues prove it, and the endings.
- `CaseEvaluator` (pure): given a suspect and chosen clues → correct / right person but weak
  evidence / wrong person.
- An **Accusation** screen (pick a suspect, then up to 3 clues) and an ending screen.
- Tests: every outcome; the data's required clues all exist in `clues.json`.

### Phase 5 — The first case (content)
- Write the case: setting, victim, 4–5 characters with motives and alibis, the clue trail.
- Build 3 maps from the existing tiles, place characters and props, write dialogue.
- Extend `DataConsistencyTest`: every dialogue/clue/flag reference resolves, every clue is
  obtainable, the case is solvable.
- Play-test the whole case start to finish.

### Phase 6 — Remove the Pokémon game
- Delete or move out the Pokémon-specific code, data and assets; drop their tests.
- To make this gradual, the Pokémon code can first go behind a CMake option
  (e.g. `RPGENGINE_POKEMON`, default off once phase 5 is done), then be deleted piece by piece.
- Optionally split the code into an `engine/` library and a `games/<name>/` folder.
- Remaining sprites, tiles and audio: check where they came from before a public release.

## Open questions (decide by phase 3)

Setting and art decide clue icons and which maps can be reused, so settle these before the
Notebook screen is built, not in phase 5.

- Setting and tone: modern, historical, fantasy? A campus mystery would reuse the current maps.
- Art: are the current overworld tiles and NPC sprites usable for a non-Pokémon game?
- A wrong accusation: game over, retry, or a "bad ending" that still ends the case?
- Any pressure (time of day, limited questioning), or none for the first case?

## Starting a new session

Open Claude Code in this folder (`C:\Users\aaasw\Desktop\RPGEngine`) and say, for example:
> Read docs/DETECTIVE_PLAN.md and CLAUDE.md, then start phase 0.

Build and test as in `CLAUDE.md` (`cmake --build build -j4`, `ctest --test-dir build/tests`).
`PTSD/lib/` dependencies are already downloaded. If CMake rejects `build/` because it was
configured in another folder, configure a fresh one.
