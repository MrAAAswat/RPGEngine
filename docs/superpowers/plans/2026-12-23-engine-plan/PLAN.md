# PLAN.md: one implementation plan for the new direction

Written by the lead agent from the three passed reports (A rendering 99/100, B editor and NPCs 100/100, C story graph 100/100) and their review rounds, all in this folder. Base: `editor/move-and-npcs` merged first (409 tests).

Rules for every phase: one branch and one PR; headless tests; new files in `engine/files.cmake`; CLAUDE.md, README and DETECTIVE_PLAN updated; every `tests/play/*.play` passes with `--hidden`; `check_map all` passes; no new warnings. From phase 13 on, every phase that changes the screen is also gated by `--compare-dumps` (local before/after dumps, `--max-pixels 0` unless the phase says otherwise).

Lanes: **E** = editor (B), **S** = story (C), **R** = rendering (A). The order works for one developer. A second developer can take lane R from phase 13 on; its only links to the other lanes are B6 (A's API design) and C10 (A9's overlay).

## 1. Roadmap

| # | Branch | Step | Lane | Days | Needs | Tests → ctest |
|---|---|---|---|---|---|---|
| 11 | `phase11/editor-safety` | B1 | E | 3 | n/a | +5 → 414 |
| 12 | `phase12/ta-lockout-fix` | new | S (content) | 0.5 | n/a (parallel with 11, 13) | +1 → 415 |
| 13 | `phase13/render-measure` | A1 | R | 2 | n/a | +7 → 422 |
| 14 | `phase14/story-index` | C1 | S | 2.5 | n/a | +8 → 430 |
| 15 | `phase15/json-journal` | B2 | E | 4.5 | 11 | +12 → 442 |
| 16 | `phase16/kind-metadata` | C3 | S | 3.5 | n/a (parallel with 15) | +5 → 447 |
| 17 | `phase17/npc-names` | B3 | E | 4.5 | 15, 16 (schema order) | +6 → 453 |
| 18 | `phase18/rule-form` | C6 | S | 4 | 16 | +6 → 459 |
| 19 | `phase19/npc-inspector` | B4 | E | 5.5 | 17, 18 | +7 → 466 |
| 20 | `phase20/play-from-here` | B5 | E | 3 | 11 | +6 → 472 |
| 21 | `phase21/editor-latency` | B6 | E | 3.5 | 11 | +3 → 475 |
| 22 | `phase22/story-module` | C4 | S | 5 | 14, 16 | +11 → 486 |
| 23 | `phase23/story-view` | C7 | S | 7 | 14, 22 | +5 → 491 |
| 24 | `phase24/studio-shell` | B10 | E | 4 | 15, 14 | +4 → 495 |
| 25 | `phase25/story-edit` | C8 | S | 7 | 15, 18, 23, 24 | +3 → 498 |
| 26 | `phase26/palette-selection` | B8 | E | 6.5 | 17 | +5 → 503 |
| 27 | `phase27/story-search` | C2 | S | 5.5 | 14 | +10 → 513 |
| 28 | `phase28/story-scripts` | C5 | S | 1.5 | 20, 22, 27 | +3 → 516 |
| 29 | `phase29/zones-tool` | B7 | E | 3 | 15 | +6 → 522 |
| 30 | `phase30/ptsd-hot-path` | A2 | R | 1 | 13 | +4 → 526 |
| 31 | `phase31/load-memory` | A3 | R | 1.5 | 30 | +0 → 526 |
| 32 | `phase32/cull-npcs-items` | A4 | R | 1.5 | 13 | +4 → 530 |
| 33 | `phase33/animation-clock` | A5 | R | 2 | 13 | +5 → 535 |
| 34 | `phase34/novice-pack` | B9 | E | 4.5 | 17, 19 (only if non-programmers author) | +4 → 539 |
| 35 | `phase35/dialogue-canvas` | C9 | S | 5.5 | 23, 25 | +3 → 542 |
| 36 | `phase36/batched-renderer` | A6 | R | 6.5 | 30-33 | +9 → 551 |
| 37 | `phase37/static-ground` | A7 | R | 2.5 | 36 | +3 → 554 |
| 38 | `phase38/pacing-window` | A8 | R | 4.5 | 33 (better after 36) | +14 → 568 |
| 39 | `phase39/dev-overlay` | A9 | R | 2 | 13 (better after 38) | +2 → 570 |
| 40 | `phase40/story-pane` | C10 | S | 1.5 | 39, 22, 18 | +1 → 571 |
| 41 | `phase41/lights-particles` | A10 | R | 5 | 36, 38 | +3 → 574 |

Each phase's test delta is independent of order: if a phase is dropped or moved, drop or move its delta. Phases 16, 17 and 22 each regenerate `Resources/schemas`, so merge them in order and regenerate at each merge.

Corrections the lead made while merging:
- The condition/effect picker (`RuleForm`, `KindCatalog`, `RuleFormWidget`) is built in C6 (phase 18). C3 only adds the typed metadata it needs.
- The JSON layer uses B's names (`JsonEdit`, `EditJournal`). C had asked for `JsonDocument`/`EditSession`; those map onto B's API.
- A designed the dirty-rectangle redraw API, but no A step builds it. It is built in B6 (phase 21).
- C6's screenshot check needs `--story-view`, which only arrives in C7, so the check moves to phase 19.

## 2. Phases

**11 Editor safety (B1).** No editor silently edits a build copy, and all three games take the one-window lock.
- `ViewerProcessAlive(pid, ownName)` accepts the running exe's own name.
- The LostProperty and sample CMake copy steps write `Resources/.copied-by-build`. `WhyNotEditable()` refuses a root that has it; `--edit-copy` overrides.
- New `FallbackImages` (an `ImageSource`), driven by `Resources/assets-from.txt`. `MapViewerModel::m_Images` changes from `PngIO` to `FallbackImages`, and `Problem(AssetForm)`, `Thumbnail` and `Art` go through it.
- Fix the stale spec lines 24 and 77 and CLAUDE.md:235.
- Tests: `MapViewerModelTest.AViewerOfAnyOfOurGamesHoldsTheLock`, `.ABuildCopyIsNotEditable`; `FallbackImagesTest.MissingImagesComeFromTheFallback`, `.NoFallbackFileMeansMissing`; `CommandLineTest.EditCopyIsAFlag`.
- Checks: a LostProperty `--screenshot` shows the refusal; the sample's source maps draw with no pink squares.

**12 TA lockout fix (content, found by C).**
- Problem: if the Chief hands over the card first, the clue `ta_handed_over_card` can never be obtained. NPC 101's `then` sets `met_ta1` only when the player has no card, and `first_clue` needs `met_ta1`.
- Default fix: add `"else": [{"set_flag": "met_ta1"}]` to NPC 101's `if` effect, and reword the clue so it fits either way (wording for the owner to approve). Remove the 13 dead `flagOnInteract` fields in a separate commit the owner approves.
- Test: `CasebookTest.TaClueAfterTheChiefsCard`.
- Play script: `tests/play/ta_after_chief.play`.
- `--check` stays at 9 warnings.

**13 Measure (A1).** Numbers and the dump comparison gate, before any rendering work.
- `RenderStats` and `ImageDiff`.
- `Map::DrawnCounts()` and `render.*` in `Snapshot()`.
- `--perf` (adds a PERF line to `report.txt`).
- `--compare-dumps A B [--max-pixels N]`.
- An informational CI step that compares this PR's dumps with the latest green `main` dumps (`gh run download`, `actions: read`, `continue-on-error`).
- Tests: 7.
- Play script: `render_counts.play`.

**14 Story index (C1).** A correct story report, plus `StoryIndex`/`StoryRef` (`kind:id[#/pointer]`).
- Fixes in the story report:
  - `flagOnInteract` is counted only for NPCs with sight.
  - NPC `looks` are walked.
  - NPC → dialogue-tree links appear.
  - Every trigger is shown.
  - `case.json` is read through `GameDefinition::AddStoryUses`.
  - Mermaid quotes are escaped.
- Tests: 8.

**15 JSON layer and journal (B2).**
- `JsonEdit::Apply/Locate` changes JSON while keeping the rest of the text exactly as it was.
- `EditJournal` gives undo across several files.
- New props and warps become undoable.
- Tests: 12.

**16 Typed kind metadata (C3).**
- `ArgSpec` added to `KindInfo`; `Rules::AddNames/Names/DescribeEvent`.
- All 20 `Describe` calls and 10 events are updated at once, so no `-Wmissing-field-initializers` warnings appear.
- Schemas regenerated.
- Tests: 5.

**17 NPC names and New person (B3).**
- Optional `"name"` field.
- Free ids: 100-199 first, then 1000-1999.
- Placing an NPC offers "Same person" or "New person like this".
- A read-only inspector shows warnings.
- Tests: 6.

**18 Rule form (C6).**
- Pure `RuleForm` and `KindCatalog`, plus `bool RuleFormWidget::Draw(RuleForm&, const KindCatalog&)`.
- Round-trips every rule in *The Finals*.
- Tests: 6.

**19 NPC inspector (B4): quest flags on NPCs, delivered.**
- `visibleIf`, `looks[].if`, `dialogue[].if` and `then` are edited through the picker, with flag names from `StoryIndex`.
- A story-state dropdown shows the map as it looks in that state.
- Inline lines, movement, patrol and sight are editable.
- Tests: 7.
- Checks: `map_parity.play`, plus `--state` screenshot pairs.

**20 Play from here (B5).**
- A `play` script command that hands the keyboard back to the player.
- `PlayFromHere` + `ProcessLauncher`.
- Tests: 6.
- Play script: `from_here.play`.
- The hand-over needs a person to try it.

**21 Editor latency (B6).** Target: from an edit to the new picture in ≤100 ms (p95) on NTUT in Debug; today it is 138-184 ms.
- A fast path when no data file changed.
- A's `MapPreview::DirtyRect/RenderRect` and `MapViewer::UploadRect` (`glTexSubImage2D`).
- `--bench N`.
- Tests: 3.
- If the target is still missed, A's GPU canvas comes after phase 36.

**22 Story module (C4).**
- `story.json`: quests, situations with `when`/`after`/`ends`, and a flag registry.
- The `Story` GameModule, saved as `modules.story.reached`, with no save-version bump.
- The `situation` condition and the `SituationReached` event.
- *The Finals*' own `story.json`.
- Tests: 11.
- Play script: `story.play`.

**23 Story view (C7).**
- `--story-view` draws on its own `ImDrawList` canvas; no new dependency.
- `StoryLayout` arranges the blocks headlessly: 14 blocks in 7 columns for *The Finals*.
- Badges show what StoryReach says about each block.
- "Open in VS Code" jumps to the right line.
- A game without `story.json` gets a view derived from its data.
- Tests: 5.
- Screenshots go to CI.

**24 Studio shell (B10).**
- One docked window: `EditorShell::Add(std::unique_ptr<EditorPanel>)`.
- `EditorContext` holds the journal, rules, model, `Reveal(ref)` and `PlayFromHere`.
- The story view becomes a panel.
- Layout is saved in `mapview/studio.ini`.
- Tests: 4.

**25 Story editing (C8): the story graph, editable, delivered.**
- `when` and `after` are edited with the picker.
- A block can create a `SituationReached` trigger.
- New flags can be created.
- A flag can be renamed across files in one undo step.
- Tests: 3.
- **The core path ends here.**

**26 Palette and selection (B8).**
- Category tabs with names; drag and drop.
- Rectangle select, `MoveMany` and `Stamp`.
- Shortcuts; problems drawn on the map; a first-run guide.
- Tests: 5.

**27 Order-aware story search (C2).**
- `StorySearch` + `ConversationWalker`.
- `GameContext::RestoreFlags` + `FlagsGuard`.
- Lockouts become `--check` warnings.
- Tests: 10. `StorySearchTest.ReportsSearchTime` prints the time and fails only above 10 s.

**28 Situation scripts (C5).**
- `PlayScriptFor(situation)` and a `settle` command.
- "Play this situation" from the graph.
- Tests: 3.

**29 Zones tool (B7).**
- Zones are drawn and edited in the editor and written to `zones.json` through `JsonEdit`.
- Moving or deleting something a trigger names by x,y gives a warning.
- Tests: 6.

**30 PTSD hot path (A2; the only PTSD phase).**
- The uniform location is looked up once, the program validated once (debug only), and the texture unit limit queried once.
- GL debug output only when `PTSD_GL_DEBUG` is set.
- The renderer skips invisible objects and uses `stable_sort`.
- `RemoveChildren`, and a `drawCalls` counter.
- Tests: 4.
- CLAUDE.md gets a "Local PTSD changes" list.

**31 Load and memory (A3).**
- One-pass `ClearMap`.
- Props share images.
- Water is built only when the map has water.
- NPC file checks are cached.
- Targets: NTUT round trip 218 → ≤70 ms; BIG200 17 s → <1 s.

**32 Cull NPCs and items (A4).**
- `ViewCull`.
- `NPC::SetInView/ApplyVisibility`.
- Target: 1,000 NPCs shown, 23.3 → ≤13 ms.
- Tests: 4.

**33 Animation clock (A5).**
- `SpriteAnimation`/`AnimationClock`, driven by `GameInput::DeltaMs`, in NPC, Player and Vehicle.
- Tests: 5.
- Play script: `walk_frames.play` (the StartLab walking dump run twice and compared). The NTUT car dumps are dropped until the car has a multi-frame sprite.

**34 Non-programmer pack (B9; only if decision 1 says so).**
- A sprite import wizard.
- Plain-language errors.
- Simple mode.
- A History panel.
- Tests: 4.

**35 Dialogue canvas (C9).**
- Dialogue trees edited on the canvas: rename nodes, edit choices and `present`.
- Tests: 3.

**36 Batched renderer (A6).**
- `TextureAtlas` (with `texelFetch`), `Camera`, `MapDrawList` and `SpriteBatch` draw the map.
- Item z comes from `items.json`, changed both in `MapCatalog.cpp:260` and in `Item.cpp:16`.
- Gate: `--compare-dumps --max-pixels 200`.
- Targets: NTUT ≤4 draw calls and ≤4 ms.
- Tests: 9.

**37 Static ground (A7).**
- One instance buffer per map.
- Target: BIG200 50.7 → <5 ms.
- Tests: 3.

**38 Pacing and window (A8).**
- `App::Step/Draw` split.
- `FramePacer` at 60 Hz.
- `StepInput` keeps each key press until a step uses it.
- A virtual 1280x720 framebuffer.
- `--window WxH` and display settings.
- Tests: 14, including `StepInputTest.KeyDownCarriedOverZeroStepFrame`.

**39 Developer overlay (A9).**
- `DevOverlay::AddPane(name, fn(DevContext&))`, drawn after `EndFrame`, so it never appears in dumps.
- Tests: 2.

**40 Story pane (C10).**
- An in-game pane that shows the situations reached, what is still missing, and buttons to set up a situation.
- Tests: 1.

**41 Lights and particles (A10).**
- Lighting in `display.json` and a `light` field in `props.json`.
- A light framebuffer, plus a CPU version so the editor shows lights.
- A seeded `ParticleSystem`.
- Tests: 3.

Cleanups to make when writing each phase's spec:
- In A's risk table, 0.01% becomes 200 px (0.02%).
- A's "about 6 µs per NPC" becomes "0.5-6 µs, unresolved".
- LostProperty's prop ids are "300-316 and 999".
- The sample's CMake also copies `Fonts`.

## 3. Totals

| Tier | Phases | Days |
|---|---|---|
| **Core**: friendly map creation with people, props and tiles; quest flags on NPCs; an editable story graph with conditions picked from lists (owner as the author) | 11, 12, 14-26 | **≈64** |
| Added to the core if non-programmers author | 34, 35 | +10 (core ≈74) |
| Recommended foundation: cheap performance work, order-aware story checks, situation scripts, zones | 13, 27-33 | +18 |
| Optional extras: batched renderer, static ground, pacing and window, overlay, story pane, lights and particles | 36-41 | +22 |
| **All** | 31 phases | **≈114** |

Schedule phase 13 early anyway: its `--compare-dumps` is the gate for every later phase that changes the screen.

## 4. Decisions only the owner can make (most important first)

1. **Who authors stories: you alone, or non-programmers who never open JSON?**
   - Default: you, for now, without designing others out.
   - If others will author: phases 34 and 35 join the core (+10 days); simple mode becomes the default; strict flags; A8 becomes needed.
2. **May the editor create `npcs.json` entries and add a `"name"` field?**
   - Default: yes, with `name` optional.
   - Without it, quest flags on NPCs stay JSON-only.
3. **Does `after` gate situations at runtime?**
   - Default: only for when a situation counts as reached; content isn't gated unless it uses the `situation` condition. `--check` warns when a situation's `when` can hold before its `after`.
4. **"Beyond SDL2": scale first or look first?**
   - Default: the cheap scale foundation (8 days). The batched renderer only when you want maps bigger than NTUT or crowds; lights after that.
5. **The TA lockout fix and the 13 dead `flagOnInteract` fields.**
   - Default: `else: set_flag met_ta1` plus reworded clue text; remove the dead fields in a separate commit.
6. **Fixed timestep in real play.**
   - Default: yes, at 60 Hz with vsync. Scripted runs are unchanged.
7. **Revisions to the DETECTIVE_PLAN deferred list.**
   - Do: camera culling, built-in profiling, fixed timestep, and a node editor on its own canvas.
   - Keep deferred: hot reload, chunking, spatial indexes and ECS.
8. **Renaming a flag after a release.**
   - Default: a `"was"` alias, applied when a save loads.
9. **Hardware and GL target.**
   - Default: stay on GL 4.1 core.
   - Optionally add the Optimus/AMD exports so laptops use their dedicated graphics card.
10. **Every action saved at once, even for non-programmers.**
    - Default: keep it, with a History panel and backups.

## 5. The first three phases, ready for superpowers:writing-plans

**Phase 11, `phase11/editor-safety` (3 days).**
1. `MapViewerModel::ViewerProcessAlive(int pid, const std::string& ownExeName)` (MapViewerModel.cpp:718-738); callers pass `SelfPath().filename()`.
2. `games/lost_property/CMakeLists.txt:14-17` and `games/sample/CMakeLists.txt:10-20` write `Resources/.copied-by-build`.
   - `WhyNotEditable()` refuses such a root with "this is the build folder's copy; the next build overwrites it; set RPGENGINE_RESOURCE_DIR".
   - `--edit-copy` overrides it (`ParseCommandLine` table, main.cpp:72-76).
3. `engine/include/FallbackImages.hpp/.cpp`, an `ImageSource` wrapping `PngIO`.
   - It reads images missing under the root from the folder named in `Resources/assets-from.txt`.
   - `MapViewerModel::m_Images` becomes a `FallbackImages`.
   - Add `games/sample/Resources/assets-from.txt`.
4. Correct spec lines 24 and 77 and CLAUDE.md:235, and describe the marker and the fallback in CLAUDE.md.
5. Tests: the 5 above. ctest 409 → 414.
6. Verify:
   - LostProperty `--map-view Platform --edit --screenshot` shows the refusal.
   - The sample's source maps draw with no pink squares and 0 errors.

**Phase 12, `phase12/ta-lockout-fix` (0.5 day, after the owner approves the wording).**
1. NPC 101's `then[0]` in `npcs.json` gains `"else": [{"set_flag": "met_ta1"}]`. Reword `ta_handed_over_card` in `clues.json`.
2. Test: `CasebookTest.TaClueAfterTheChiefsCard`, with the real rules and triggers. Give StudentCard, run NPC 101's `then`, emit `DialogueEnded{npc:"101"}`, let the triggers handle it, then expect the clue. ctest 414 → 415.
3. Play script: `tests/play/ta_after_chief.play`, a copy of `talk_to_ta.play` with `give StudentCard` before the warp.
4. Verify: `--check` still shows 9 warnings and every play script passes. Record the decision in DETECTIVE_PLAN.

**Phase 13, `phase13/render-measure` (2 days).**
1. `RenderStats` (`FrameCounters`; `FrameTimes` as a ring of 600 with `Percentile`).
2. `ImageDiff::Compare` (differing pixels, max delta, bounding box).
3. `Map::DrawnCounts()`; `"render"` in `Snapshot()`; `--perf` writes a PERF line.
4. `--compare-dumps A B [--max-pixels N]`; exits 1 over the limit.
5. The CI compare step: pull requests only, `continue-on-error`.
6. Tests: 7. Play script: `render_counts.play`. ctest 415 → 422.
7. Verify: `--perf` reproduces A's ranges (NTUT about 9.4-10.6 ms with the grade, Debug), and before/after dumps differ by 0 pixels.
