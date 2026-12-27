# Phase 42: the tools tell the truth

**Goal:** `--check`, the play scripts and the studio never say "fine" about content that is broken, and never crash on it.

**Why first:** every later phase is accepted or rejected by these tools, and today they can pass a broken game: a play script
passes with the menus invisible, `--check` says OK to a quest whose goal is walled off, and one wrong value type stops it without
naming the file. Found by an evaluation on 2026-12-25/26 (four viewpoints: genre, newcomer, agent, C++ programmer) that agreed on
this order: 42 the tools, 43 the game's own faults, 44 a front door (New game, Open, Play, Export), then authoring without JSON,
then numbers and effects that take time.

**How it was split:** four tasks that barely share files, each in its own worktree and branch from the same base commit, then
joined here in the order A, B, D, C.

## Global Constraints

- **No picture changes.** Every dump of every script in `tests/play/` is the same as before the phase
  (`RPGEngine --compare-dumps BEFORE AFTER`, 0 pixels).
- One commit per fault, each with a test that fails before the fix. Tests are headless (`tests/`, listed in `engine/files.cmake`).
- Out of this phase: new rule kinds, new panels, searching quests separately, scripts that walk, `--json`, checking files against
  their schemas.
- Engine code (`engine/`) names no game. New code takes a `GameContext&`, not globals. Errors name the file and the field.
- C++17, `PascalCase` classes, `m_Name` members, 4-space indent; format only the lines you change (`.clang-format`). No new
  compiler warnings.
- Comments and messages in plain English, in the style of the code around them.
- `PTSD/` is not touched.
- Do not edit `CLAUDE.md`, `README.md` or `docs/CONTENT.md`: put what they should say in your report; it is joined at the end.

## Base (done before the tasks)

`JSON_Diagnostics` is ON for the whole build, so an nlohmann::json type error says where the value is:
`[json.exception.type_error.302] (/triggers/1/once) type must be boolean, but is string`.

---

### Task A: Scripts and small tools (faults 11, 14, 16, 13)

**Files:** `engine/src/main.cpp`, `engine/include/Playtest.hpp`, `engine/src/Playtest.cpp`, `engine/src/PersonWindow.cpp`,
`engine/include/NpcEditor.hpp`, `engine/src/NpcEditor.cpp`, `engine/src/Map.cpp` (one line), `games/sample/CMakeLists.txt`,
`tests/PlaytestTest.cpp`, `tests/NpcEditorTest.cpp`, `tests/CMakeLists.txt`.

**A1, fault 11: an error the game logs fails the script.**
- While a play script drives the game, every message logged at error level or above (spdlog's default logger, which `LOG_ERROR` uses) is a
  failure: one line in the report, `the game logged an error: <text>`, and the run ends `FAILED`, exit code 1.
- The runner's own messages (`[play] ...`) don't count twice. Errors logged before the first frame (while the game starts) count.
  After the command `play` hands the game to the player, errors no longer count.
- The same text logged many times is reported once, with how often it came: `(37 times)`.
- `Playtest` stays free of SDL and GL, and what it does with a logged error is tested in `PlaytestTest` without a window. The logger's sink is
  installed by `main`, before `App` is made.
- `Map::LoadConnections` writes its "Could not open connections file" to `std::cerr`; make it a `LOG_ERROR`, so it counts.
- Prove it on the real program: `PTSD_ASSETS_DIR` pointing at an empty folder makes `tests/play/bag.play` log 20 errors and
  pass today (exit 0); after the fix it must fail (exit 1). All 24 scripts log no error today and must still pass.

**A2, fault 14: a tool's output is only its output.**
- While a content tool runs (`RunContentTool`), log lines go to stderr, so `RPGEngine --story-script X > f.play` writes a script that runs, and
  `--story-report > f` and `--map-text M > f` hold no log lines.
- Test: a ctest that runs the real program with its output sent to a file (a `cmake -P` script is fine) and fails if the
  file has a `[info]` line or, for `--story-script`, doesn't start with `#`.

**A3, fault 16: the sample's data reaches its program.**
- `games/sample/CMakeLists.txt` copies its Resources only after linking, so after a JSON edit a build says "no work to do" and keeps the
  old text. Copy on every build, the way `games/lost_property/CMakeLists.txt` does, `.copied-by-build` included.
- Prove it: build, change a line of a JSON file in `games/sample/Resources/data`, build again, and see the copy change; then put
  the line back.

**A4, fault 13, the guard only.**
- In the person window, **a conversation instead** replaces the lines the author typed. While any line is typed it can't be pressed,
  and pointing at it says why: `Take the lines away first: a conversation would replace them.`
- The decision is a pure function in `NpcEditor`, tested in `NpcEditorTest`; `PersonWindow` only draws it.
- Making a new conversation from the lines is a later phase.

---

### Task B: Wrong value types (fault 7)

**Files:** the loaders and readers of `Resources/data/*.json`: `engine/src/Map.cpp` (NPCs, props, items), `ItemDatabase.cpp`, `Triggers.cpp`,
`Dialogue.cpp`, `Zones.cpp`, `Story.cpp`, `MapCatalog.cpp`, `StoryIndex.cpp` (its `Read...` functions, not `NamesIn`),
`StoryReach.cpp`, `StorySearch.cpp` (only what reads data files), `NpcRules.cpp`, `MapChecks.cpp` (only `MapSet`), the `Check...` functions
in `ContentTools.cpp` that read files, and the games' own (`CaseFile.cpp`, `Casebook.cpp`, `DetectiveGame.cpp`, `LostProperty.cpp`).
New: `tests/WrongTypesTest.cpp`; a small header for the shared helper if you need one.

**Today:** a value of the wrong type in 23 of The Finals' 223 distinct fields ends `--check`, the studio and the game with an uncaught exception
that names no file. They are: npcs `id`, `texture`, `flagOnInteract`, `sightRange`; triggers `id`, `on`, `once`; dialogues `id`,
`start/*/node`, `nodes/*`, `nodes/*/goto`, `nodes/*/choices/*/goto`; items the list itself, an entry, `id`, `shopTexture`, `name`,
`category`, `buyPrice`, `sellPrice`; zones `id`, `map`; case `suspects/*/id`.

**Required:**
- Whatever type any value in any data file has, `--check`, `--story-report`, `--map-text`, `--map-image`, `--story-view`, `--map-view` and the
  game don't crash.
- The wrong value is reported as every other mistake is: file, which entry, which field, what was expected
  (`triggers.json: trigger "first_clue": "once" must be true or false`). Where a loader has such a message already but
  something else throws first, let the message win. Where there is none, say it from the exception, without its
  `[json.exception...]` prefix: `items.json: item "Axe": /items/0/buyPrice: must be a number, not a string`.
- **Catch per entry, not per file:** one broken entry is left out and named; the entries after it load. Readers that go through a file a
  loader has judged already (`StoryIndex`, `StoryReach`) leave a broken entry out without a second message.
- Report also these, which pass silently today though the game reads them: npcs `movement`, `movement/type`, `moveInterval`,
  `wanderRadius`, `patrolPoints` and its `x` and `y`, `movement/facing`; triggers' event fields whose described type
  (`Rules::DescribeEvent`) the value doesn't have (`map` = 7, `x` = "x", `value` = "yes"); props `animMode`, `frameDelay`;
  bgm_mapping's values. First make sure that no file of the three games has one.
- Not schemas: check a field where it is read.

**Test, `WrongTypesTest`:** walks every distinct field of every data file of The Finals (list indices, node names, flag names, map names and
ending names collapsed), puts a value of the wrong type there in a copy, runs what `--check` runs **except the story search**,
and expects no exception and a problem that starts with the file's name. Fields the game doesn't read (`_comment`, `$schema`, the
old `flags` of an NPC) are a short list in the test, each with its reason. One test per file, so ctest can run them side by side; no
single test over 15 s in a Debug build (copy only `data/` and `maps/`, and take the images from the source folder with
`assets-from.txt`).

---

### Task C: What `--check` runs, prints and claims (faults 9, 10, 12)

**Files:** `engine/include/ContentTools.hpp`, `engine/src/ContentTools.cpp`, `engine/src/main.cpp` (only the `--check` part),
`engine/include/StorySearch.hpp`, `engine/src/StorySearch.cpp`, `engine/src/StoryIndex.cpp` (only `NamesIn` and its callers),
`engine/include/Rules.hpp`, `engine/src/Rules.cpp`, `tests/ContentToolsTest.cpp`, `tests/StorySearchTest.cpp`, `tests/StoryIndexTest.cpp`,
`tests/LostPropertyTest.cpp`.

**C1, fault 12: names come from the kind's `ArgSpec`.**
- `NamesIn` exists twice (`StorySearch.cpp:151`, `StoryIndex.cpp:27`) and finds a name in an object only under the key
  `item`. A kind whose object calls it `name` hides its lockouts silently.
- One shared function next to `ArgSpec`, used by both: the names an argument gives for the kind's topic, by its spec (`NAME`,
  `NAMES`, `ITEM`, and an `OBJECT`'s fields that take names from the topic's source).
- The story report of all three games stays byte for byte the same; if a difference is a real improvement, show it in your report.
- Test: a story with one thing that two people want, whose kind takes `{"name": ..., "by": 1}`, reports the same lockout as when the
  key is `item`.

**C2, fault 9: checks print as they finish, and the search has a limit.**
- The cheap checks run first and each finding is printed when it is found. The maps' warnings follow. The story search is
  last, and runs only if there is no problem; if it doesn't run, a line says so and why.
- The search stops after a fixed count of moves played, never a time, so the same files give the same answer on every machine. Moves taken at
  once (`Saturate`) count too: that is where an item handed out without end spends its time. Choose the limit by
  measuring: at least 4 times what The Finals needs, and about 10 s at most in a Debug build here on content that reaches it. Say what
  you measured.
- `--check --full` searches without that limit (the caps there are today stay), so nothing that can be checked now is lost.
- When the search stopped, or left ways unfollowed, the last line is not "OK". It says that no problems were found but not everything was
  checked, and what is missing, with the quests or the thing it was busy with where that is known. The exit code is then 3. 0 stays "all
  checked, no problems", 1 "problems", 2 "wrong arguments".
- `--story-scripts` and the studio's and overlay's searches keep working as they do now.

**C3, fault 10: a story that can't be finished is a problem.**
- Problems (exit 1), where they are warnings today: a situation of any quest that can never be reached, a quest none of whose ends
  can be, and a flag that isn't in story.json's list but looks like a typo of one that is.
- Still warnings: a listed flag nothing uses, and lockouts (one order of play loses something).
- None of the three games has one of these today: check that first.

**C4: findings as data.**
- `CheckAll` gives its findings as a list of `{severity, file, line if known, message}`, made once where it returns them, not in every check, so
  that the studio can list them later. The words don't change. `--check` prints from it. No new panel and no `--json`.
- If this grows beyond that, leave it out and say so.

---

### Task D: Walled-off goals (fault 8)

**Files:** `engine/include/MapChecks.hpp`, `engine/src/MapChecks.cpp`, `engine/src/MapCatalog.cpp` and its header if an entry needs one more fact,
`engine/src/StoryScript.cpp`, `engine/src/FriendlyErrors.cpp`, one call in `engine/src/ContentTools.cpp`, `tests/MapChecksTest.cpp`,
`tests/StoryScriptTest.cpp`, `tests/FriendlyErrorsTest.cpp`.

**Today:** `Finder::CheckReach` (`MapChecks.cpp`) walks from every cell the player can enter a map on and warns about people and items they can't
get to. Zones and examined cells aren't looked at, so a quest whose goal is behind a wall gets "OK".

**Required:**
- The same walk also judges: a zone that a trigger waits for (`ZoneEntered`) when none of its cells can be walked to, and a cell a
  trigger waits at by `x` and `y` (`PropExamined`) when the player can't stand next to it (nor across a counter, as the game allows).
- A cell is a wall only if nothing in the data can open it. As now, a person who can be away and an item that can be picked up don't
  block.
- These are **problems**, not warnings: `--check` exits 1. So is a person who does something (`then`, or a conversation tree) or an item, that
  can't be reached. A person who only talks stays a warning, as now.
- The message names the thing, the trigger that waits for it, the map and the cell, and says that the player can't get there from where they
  enter.
- An error on a map must not stop anyone from repairing it: check that such a finding doesn't turn editing off in the studio
  (`MapViewerModel::WhyNotEditable`) or keep an old picture up, and add a test for it.
- `FriendlyErrors::Plain` says each new message in words (Simple mode).
- Generated story scripts (`StoryScript`) say in their opening comment that they warp and don't walk, so they don't prove that a
  place can be reached on foot.
- None of the three games may get a new finding. If one does, it is either a real fault, to report, or the rule is wrong.
- Tests: a zone behind a wall, one with a way in, one whose way is blocked by a person who can leave, a `PropExamined` cell walled off and one
  across a counter.

---

## Joining and finishing (after the tasks)

1. Join A, B, D, C on `phase42/honest-tools`, building and testing after each.
2. All tests; all play scripts, compared with the pictures from before (0 pixels); the story scripts of all situations; `--check` on the three
   games; the wrong-type run on the real program.
3. `CLAUDE.md`, `docs/CONTENT.md` and `README.md` from the four reports.
4. A review of the whole branch.
