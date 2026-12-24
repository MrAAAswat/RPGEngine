# Analyst C: the story/quest graph editor ("situations" as blocks on a timeline with branches)

Branch `editor/move-and-npcs`, repo untouched. Raw outputs and prototypes are in `analysis\C\`. **V** = Verified (ran or checked), **R** = Read in code, **I** = Inferred. Debug timings: relative only.

---

## 1. Current state

### 1.1 Measurements (commands run from my folder)

| Command | Result |
|---|---|
| `build/RPGEngine.exe --story-report story.md` | exit 0, 243 lines, 0.15 s (3 runs: 0.151/0.153/0.158 s). Output is the same every run (`cmp`). **V** |
| `build/RPGEngine.exe --check` | exit 0, `OK: no problems (9 warnings)`, 0.48 s. **V** |
| `build/RPGEngine.exe --schema schemas` | 6 schemas (npcs, triggers, dialogues, zones, clues, case), identical to `Resources/schemas/` (`diff -r`). **V** |
| `LostProperty.exe --story-report / --check` with `RPGENGINE_RESOURCE_DIR=games/lost_property/Resources` | exit 0. Report has 6 flags, 5 items and 1 screen. `--check` OK. **V** |
| `RPGEngineSample.exe --check` with `RPGENGINE_RESOURCE_DIR=games/sample/Resources` | **exit 1, 6 problems** (`tiles/Grass1.png` and others can't be loaded). Run against `build/games/sample/Resources` it is OK. **V** |
| `ctest --test-dir build/tests` | **409/409 pass**, 63 s. CLAUDE.md §6 says 400, so the branch has added tests. **V** |

**The story report in numbers (V, counted by script from `story.md`):** 40 rows: 15 clues, 22 flags, 2 items and 1 screen (`accusation`). That confirms the lead's figure; the screen is the 40th row. There are 64 "set by" entries and 61 "read by" entries. 19 of the setters are `flagOnInteract` entries. The rows involve 29 of the 44 NPC entries, 4 of 4 dialogues and 16 of 19 triggers. The Mermaid graph has 116 edges. The "Problems" section says "None". "Set but never read" lists 9 clues, 1 flag (`smelled_coffee`) and 1 screen. Lost Property and the sample get the same layout from the same code.

### 1.2 How the model works today

- **Rules:** one-key JSON objects, parsed once, errors name the place (Rules.cpp:114-203). `KindInfo{summary, argument, topic, use}` (Rules.hpp:62-68); `argument` is free text and becomes only a schema `description` (ContentTools.cpp:219-227). Describe calls: Rules.cpp:389-398, `open_screen` :419 (topic `screen`), `start_dialogue` Dialogue.cpp:189 (topic `""`). **R**
- **Events have no documentation:** `AddEvent` takes bare field names (Rules.hpp:81; the comment at :82 mentions event types, but none is described). Every trigger field is typed `string|integer|boolean` (ContentTools.cpp:314). **R**
- **Flags** live in the global `GameFlags::Flags`; `SetFlag` emits `FlagChanged` only on change (GameContext.cpp:6-18). **New: `TakeItem` emits no event** (:35-39). **R**
- **Triggers:** file order, fields matched as text (Triggers.cpp:53, :69-88), fired ids saved (:90-95); added by `App::InitRules` (AppDialogue.cpp:73), so `GameRuleSet` has none; 8 rounds (AppDialogue.cpp:110-130), called at App.cpp:266. **R**
- **Saves:** `LoadModules` resets all modules, then loads the sections present (GameContext.cpp:61-81): a new module needs no `SAVE_VERSION` bump. **R**
- **Games:** detective `has_clue`/`add_clue` (Casebook.cpp:83-84), `case_outcome` (CaseFile.cpp:113), `Accused` (:114), Presentables topic `clue` (DetectiveGame.cpp:24), CheckStory (:35-48); Lost Property `holds`/`hand_over` (topic `item`), `has_something`, `served`, `take_back`, `HandedOver` (LostProperty.cpp:115-147), topic `item` (LostPropertyGame.cpp:15); sample nothing (SampleGame.cpp:13). **R**
- **StoryReach** is a fixpoint over warps, NPCs, dialogue nodes and triggers (StoryReach.cpp:45-56), counting `flagOnInteract` only with sight (:74). It passes `not_flag` (:171) and `not` (no KindInfo, :162-176) **by design** (StoryReach.hpp:6-7); the new finding is the lockout that hides (§1.4). `Fires` (:131-143) checks `map`, `npc`, `dialogue`, `zone` by name and, at :137, **any field named after a KindInfo topic** (`"flag"`, `"clue"`, later `"situation"`, §3.3); other fields (`prop`, `x`, `y`, `value`) are taken to match. **R**

### 1.3 Where the story report is wrong or misleading

1. **`flagOnInteract` counts as a setter on every NPC** (ContentTools.cpp:478-479); the game reads it only in the sight check (NPC.cpp:101) and sets it after a walk-up (:404), which needs `sightRange > 0` (Map.cpp:206, :336-337). **V:** 13 of 19 entries can never fire (NPCs 101, 103, 106, 107, 110, 113, 116, 117, 118, 124, 136, 138, 139); 6 have sight (111, 127, 128, 133, 134, 137). Each affected flag also has a real `then` setter today, so nothing is hidden yet. (CLAUDE.md:93 says `sight`; the key is `sightRange`.)
2. **Game files are not read** (header :494-495): `red_ink`, half of the proof, is "never read"; case.json suspects' `if` (the four `questioned_*` flags) are missing as readers. **V**
3. **`looks` is not walked** (:475-477); Lost Property's 4 NPCs with `holds` looks are missing as readers. **V**
4. **NPC → dialogue tree link missing:** `Walk` ignores strings (:412-418), so NPC 140 → `professor` → `questioned_professor` is broken. **V**
5. **Trigger fields count only if named like a topic** (:486-488): `first_clue`'s `"npc": 101` vanishes, and the 3 say-only triggers (`first_visit_exam_office`, `exam_office_cabinets`, `ink_on_the_floor`) are absent: 16 of 19 shown. **V**
6. **Mermaid labels have inner quotes** (:523-524, `["trigger "first_clue" then"]`), likely breaking rendering. **I** (no Mermaid CLI). Fix: `#quot;`.
7. **"Set but never read" lists a screen** (nothing READS `screen`); setters on NPCs on no map (113, 104) count. **V**

### 1.4 An order bug that StoryReach can't see (new finding)

Prototype `reduced.py` branches only on steps that change something a `not_flag`/`not` reads and collapses the rest. From `PlayerHouse2F` on the real Resources: **11 such things** (`took_case_file`, `received_notebook`, `met_ta1`, the `confronted_*` flags, the cleared roadblock and trees, `event_enterNTUT`, `item:StudentCard`), **226 states, 793 branching steps, 0.89 s in Python**. In one of the 2 end states the clue **`ta_handed_over_card` can no longer be obtained**. **V**

Cause: NPC 101's `then` gives the card only if `not_flag met_ta1` and `not has_item StudentCard`; `first_clue` needs `met_ta1`; NPC 101's `flagOnInteract` is dead. The Chief (NPC 119) gives the card first in the walkthrough (first_case.play:48), and the final casebook (:281) lacks the clue; talk_to_ta.play:11 gets it only by warping to Class12F. `--check` passes because StoryReach is generous by design. Not proof, so the case stays solvable; the fix is the owner's. A naive search (`statesearch.py`) hit a 20,000-state cap in 7.5 s, so the reduction is needed.

---

## 2. Options and trade-offs

### 2.1 What a "situation" is, and where it lives

| | (a) Derived view | (b) `story.json` + runtime module | (c) Generate into triggers/npcs.json |
|---|---|---|---|
| Single truth | Perfect | Holds if it states only milestones, order, quests, flag descriptions, **no effects** | Broken: generated entries vs model; hand edits overwritten |
| Hand-written JSON | Untouched | Untouched, referenced by conditions | Mixed files, noisy diffs |
| Timeline | Derived only | Explicit `after`, checked | Lost in generated triggers |
| Saves | None | Additive `modules.story`, no bump (GameContext.cpp:61-73) | Regenerated trigger ids change `modules.triggers.fired` |
| Non-programmer blocks | No | Yes | Until round-trips break |

(b) has three variants: its own `then` per situation (behaviour in two kinds of file), compiled hidden triggers, or **behaviour kept in triggers.json as `"on": "SituationReached"`**. **Recommended: (a) first (C1/C2/C7), then (b) with the third variant.** (c) loses on truth and diffs.

**Ordering an event-driven model:** explicit `after`; else dependencies (B reads what only A-gated steps set); ties by StoryReach's first-found round (~5 lines in `Search::Run`); then id. All headless and testable.

**Quests:** `main: true|false`, `quest` per situation, `"ends": true`; check: every main situation and one end reachable (generic DetectiveGame "solvable").

### 2.2 The graph UI library

| | Own canvas on `ImDrawList` | imnodes | imgui-node-editor |
|---|---|---|---|
| New dependency | None (ImGui v1.90.4-docking is already fetched, PTSD/cmake/Dependencies.cmake:72-76) | A small library; one more GitHub download, a `FETCHCONTENT_SOURCE_DIR_*` fallback in CLAUDE.md §1, MinGW and Linux CI | A larger library, same download and fallback costs |
| Works with ImGui 1.90.4-docking | Yes | **I**: likely, needs a spike | **I**: it is known to lag behind ImGui releases, needs a spike |
| Who owns node positions | Us: positions come from a headless layout, deterministic and testable | The library keeps positions in its own context | Same, plus its own settings file |
| `--screenshot` determinism | Full control | Good | Animated navigation; more risk |
| Effort | ~500-700 lines: boxes, `AddBezierCubic` links, pan/zoom, hit tests, dragging | Less drawing code, more glue | Least drawing code, most glue |

**Recommended: own `ImDrawList` canvas** (headless layout, no download to break CI); imnodes is the fallback. A node editor overturns RPGEngine_improvements.md:217 ("Let the second game show whether it is needed"): **owner decision**; Lost Property now exists.

---

## 3. Recommended design

### 3.1 Data model: `Resources/data/story.json` (engine file, optional per game)

Built from real *The Finals* content. Every condition here is one the data already sets or reads.

```json
{
  "$schema": "../schemas/story.schema.json",
  "quests": [
    { "id": "the_finals", "title": "The Finals", "main": true },
    { "id": "the_gang", "title": "The gang that runs the town" }
  ],
  "situations": [
    { "id": "case_assigned", "quest": "the_finals", "title": "A file from the Chief's table",
      "when": [{ "flag": "took_case_file" }] },
    { "id": "sent_to_ntut", "quest": "the_finals", "after": ["case_assigned"], "title": "Notebook and student card",
      "when": [{ "flag": "received_notebook" }] },
    { "id": "on_campus", "quest": "the_finals", "after": ["sent_to_ntut"], "title": "Past the tree and the guard",
      "when": [{ "flag": "treeblock1_cleared" }, { "flag": "roadblock_cleared" }] },
    { "id": "folder_examined", "quest": "the_finals", "after": ["on_campus"], "title": "Sealed, and empty",
      "when": [{ "has_clue": "unbroken_seal" }] },
    { "id": "clerk_questioned", "quest": "the_finals", "after": ["on_campus"], "when": [{ "flag": "questioned_exam_clerk" }] },
    { "id": "seal_explained", "quest": "the_finals", "after": ["folder_examined", "clerk_questioned"],
      "title": "The professor sealed it", "when": [{ "has_clue": "sealed_by_professor" }] },
    { "id": "ink_on_the_desk", "quest": "the_finals", "after": ["on_campus"], "when": [{ "has_clue": "red_ink" }] },
    { "id": "professor_questioned", "quest": "the_finals", "after": ["on_campus"], "when": [{ "flag": "questioned_professor" }] },
    { "id": "ready_to_accuse", "quest": "the_finals", "after": ["seal_explained", "ink_on_the_desk", "professor_questioned"],
      "title": "Enough to name him", "when": [] },
    { "id": "solved", "quest": "the_finals", "after": ["ready_to_accuse"], "ends": true, "when": [{ "case_outcome": "solved" }] },
    { "id": "not_enough", "quest": "the_finals", "after": ["on_campus"], "when": [{ "case_outcome": "weak" }] },
    { "id": "wrong_one", "quest": "the_finals", "after": ["on_campus"], "ends": true, "when": [{ "case_outcome": "wrong" }] },
    { "id": "card_from_ta", "quest": "the_gang", "title": "A TA's card, before the Chief's",
      "when": [{ "has_clue": "ta_handed_over_card" }] },
    { "id": "boss_confronted", "quest": "the_gang", "when": [{ "has_clue": "boss_confronted" }] }
  ],
  "flags": {
    "took_case_file": { "about": "Picked a case file off the Chief's table", "situation": "case_assigned" },
    "questioned_professor": { "about": "Heard the professor's alibi; makes him accusable (case.json)" }
  }
}
```

- **Branches:** situations sharing an `after` with exclusive conditions (`solved`/`not_enough`/`wrong_one`). Steps into a block are derived: `folder_examined` ← `npc:143#/then/0` → `trigger:clue_unbroken_seal`; `seal_explained` ← `dialogue:exam_clerk#/nodes/seal`.
- **Single truth:** `when`, `after`, quests and flag texts exist nowhere else; `--check` requires every `when` name to be set somewhere and `after` to be consistent (§3.6).
- **Flag registry:** optional `about`/`situation`; **no `default`** (unset = false; old saves would disagree).

### 3.2 Runtime semantics: the `Story` GameModule (engine)

- `Update(GameContext&, const Rules&)` runs each overworld frame before `ProcessEvents` (App.cpp:266): in file order, a situation whose `after` are reached and whose `when` holds is latched and emits `SituationReached{situation}`, until nothing changes. Per frame (not per event) because `take_item` emits nothing; ~15 situations cost nothing.
- `CatchUp` latches silently after a load (App.cpp:119), so old saves don't fire every trigger.
- Saved as `modules.story.reached` (file order); unknown ids dropped on load, so renaming a situation is save-safe. No bump. Deterministic (file order, fixpoint, no randomness).
- Endings that return to the title (`solved`, `wrong_one`) may never be processed; they still show in graph and checks.
- Wired in `SetUpGame` (GameDefinition.cpp:28-39): `ReadIds` before `definition.SetUp` (like :31), `Define` after the game's kinds (by :38). `story.json` is optional.

### 3.3 New rule kinds and their Describe text

```cpp
rules.AddCondition("situation", [&story](const GameContext&, const json& a) { return story.Reached(a.get<std::string>()); }, checkKnownSituation);
rules.Describe("situation", {"true once the story has reached this situation (story.json)", "\"situation_id\"", "situation", Use::READS,
                             ArgSpec::Name("situation")});
rules.AddEvent("SituationReached", {"situation"});
rules.DescribeEvent("SituationReached", "a situation of story.json was reached", {ArgSpec::Name("situation").Key("situation")});
```

Topic `situation` means `Fires` (:137) and the report (:486-488) handle a trigger's `"situation"` field already; StoryReach adds `{"situation", id}` once `Possible(when)` and all `after` are got. **Rejected:** `enter_situation` (reaching without conditions breaks the invariant); scripts set up real state (§3.7).

### 3.4 Typed argument metadata and the condition/effect picker

Extends `Describe` (a trailing `KindInfo` member; C3 updates all 20 calls at once, see C3):

```cpp
struct ArgSpec {
    enum class Type { JSON, NAME, NAMES, ITEM, MAP_CELL, LINES, ENUM, INTEGER, OBJECT, LIST };
    Type type = Type::JSON;            // JSON = free-text fallback
    std::string key;                   // the field's name when it is part of an OBJECT
    std::string names;                 // NAME/NAMES: a name source ("flag", "item", "clue", "dialogue", "person", "map")
    std::vector<std::string> values;   // ENUM (constants in code only)
    std::optional<int> min, max;       // INTEGER (constants in code only)
    std::vector<ArgSpec> fields;       // OBJECT fields; LIST: fields[0] is the element
};
struct KindInfo { std::string summary, argument, topic; Use use = Use::NONE; ArgSpec spec; };
void Rules::AddNames(const std::string& source, std::function<std::vector<std::string>()> list);
std::vector<std::string> Rules::Names(const std::string& source) const;
void Rules::DescribeEvent(const std::string& type, std::string summary, std::vector<ArgSpec> fields);
```

| Kind | ArgSpec (names from) |
|---|---|
| `flag`, `not_flag` / `set_flag`, `clear_flag` | NAME / NAMES (flag: registry + StoryIndex) |
| `has_item`, `give_item`, `take_item` | ITEM (ItemDatabase) |
| `say` / `warp` / `shop` | LINES / MAP_CELL (MapNames) / LIST(OBJECT{itemName, quantity min -1}) |
| `start_dialogue` / `open_screen` | NAME (dialogue ids) / NAME (screens) |
| `has_clue`, `add_clue` / `case_outcome` | NAME (clues.json) / ENUM {solved, weak, wrong} |
| `holds`, `hand_over` / `has_something`, `take_back` / `served` (LP) | OBJECT{item: thing, person} / NAME (person, lost.json) / INTEGER min 1 |
| `situation` | NAME (story.json) |

**Schema rule:** `--schema` emits types and code constants, **never data names**, or `CommittedSchemasMatchTheRules` (ContentToolsTest.cpp:81-89) fails whenever clues.json changes.

**`RuleForm` (pure, engine/include/RuleForm.hpp)** edits one Conditions or Effects value, including `all`/`any`/`not` and `{if, then, else}`. Paths are JSON pointers.

```cpp
class RuleForm {
public:
    enum class Mode { CONDITIONS, EFFECTS };
    struct Row { std::string path; int depth; std::string kind; nlohmann::json arg; std::string error; };
    RuleForm(const Rules& rules, Mode mode, nlohmann::json value, std::string where);   // where: "npcs.json: NPC 101: then"
    const nlohmann::json& Value() const;
    std::vector<Row> Rows() const;
    std::vector<std::string> Kinds(const std::string& parent) const;        // for the "+" menu, grouped by topic
    std::vector<std::string> Choices(const std::string& path, const std::string& field = "") const;
    bool Add(const std::string& parent, const std::string& kind);           // with the spec's default argument
    bool SetKind(const std::string& path, const std::string& kind);
    bool SetArg(const std::string& path, nlohmann::json arg);
    bool Remove(const std::string& path);
    bool Move(const std::string& path, int by);
    bool Wrap(const std::string& path, const std::string& group);           // not/any/all; effects: if
    std::vector<std::string> Errors() const;      // Rules::ParseConditions/ParseEffects: the same words as --check
    std::vector<std::pair<std::string, bool>> Explain(const GameContext& game) const;   // what holds now
};
// What a picker offers. Built once from the game's Rules (ContentTools::GameRuleSet::Get()
// in the editor, the live m_Rules in the game), plus names that only tools know.
class KindCatalog {
public:
    explicit KindCatalog(const Rules& rules);
    std::vector<std::string> Kinds(RuleForm::Mode mode) const;   // registered kinds and the built-ins, grouped by topic
    const KindInfo* Info(const std::string& kind) const;          // summary, argument, topic, use, spec
    std::vector<std::string> Names(const std::string& source) const;   // Rules::Names(source) plus AddNames
    void AddNames(const std::string& source, std::vector<std::string> extra);   // e.g. every flag StoryIndex found
};

// engine/include/RuleFormWidget.hpp + engine/src/RuleFormWidget.cpp: ImGui only. The ImGui ID comes
// from the form's `where`. Returns true when the user changed the value; the host then takes
// form.Value() and writes it through B's JsonDocument.
class RuleFormWidget {
public:
    static bool Draw(RuleForm& form, const KindCatalog& catalog);
};
```

**Final picker interface: `RuleFormWidget::Draw(RuleForm&, const KindCatalog&) -> bool`.** `RuleForm` keeps the `const Rules&` for parsing and errors; `KindCatalog` holds menus and dropdowns; both come from one `Rules`, so no kind is hard-coded in any game.

### 3.5 Classes (pure / ImGui split, as MapEditor / MapViewerModel / MapEditPanel)

| Class | Pure? | Role |
|---|---|---|
| `StoryRef` | pure | `kind:id[#/pointer]`: `npc:101#/then/0`, `dialogue:exam_clerk#/nodes/seal`, `zone:back_of_the_class`, `map:Class12F@1,1`, `file:case.json#/suspects/3/if`, `clue:red_ink` (any topic); `Parse`, `Text`, `Resolve`. |
| `StoryIndex` | pure | The report's walker as a class: uses `{topic, name, ref, use}` and steps with gates and effects; games add uses via new `GameDefinition::AddStoryUses` (detective: case.json). |
| `Story` + `RegisterStoryRules` | pure (GameModule) | §3.2-3.3 |
| `StorySearch` | pure | §3.6 |
| `StoryGraph`, `StoryLayout` | pure | Situation or derived view; `Arrange(const StoryGraph&) -> std::map<std::string, Cell>`: longest-path columns, barycentre rows, id ties, integers only |
| `StoryViewerModel` | pure | Selection, filters, hover, StoryReach badges, edits via B's layer |
| `StoryViewer` | ImGui | `--story-view [--select REF] [--screenshot FILE]`, own loop like MapViewer.cpp:43-129 |
| `DialogueGraph`, `DialogueEditor` | pure | §3.8 |
| `StoryScript` | pure | `std::string PlayScriptFor(const GameRuleSet&, const StoryIndex&, const std::string& situation, std::string& error)` |

Positions are not stored in v1 (clean data diffs).

### 3.6 Validation

- **Order-aware `StorySearch`** runs on the `GameRuleSet`'s context (ContentTools.cpp:111, sprite-less `NoSprites` :101-107).
  - **State:** flags; money (`shop` spends it); inventory (`Character::GetInventory/SetInventory`, Character.hpp:47-48); module sections (`SaveModules/LoadModules`, GameContext.cpp:55-81); fired ids of a private `Triggers` defined from triggers.json (GameRuleSet has none, AppDialogue.cpp:73); reached maps.
  - **Flags are global, not in `SaveModules()`** (GameFlags.hpp:7, GameContext.cpp:6-18). C2 adds `GameContext::RestoreFlags(const std::map<std::string, bool>&)` (replaces `GameFlags::Flags`, no events) beside the existing `Flags()` (:6-8); each step snapshots and restores all five parts, and a RAII `FlagsGuard` restores the caller's flags at the end. Single-threaded, as `--check`/ctest are. Moving flags into `GameContext` (SaveSystem.hpp:158, :282, 6 test files) is optional C2b, not a prerequisite.
  - **Steps (real code):** talk to a placed NPC whose `visibleIf` holds: `ChooseSpeech` (NpcRules.hpp:53) then `then` via `Rules::Run`; enter a map (`MapEntered`, items there taken); `PropExamined`/`ZoneEntered` triggers; then `Triggers::Handle` on `TakeEvents()` for 8 rounds; a recording `ActionScreen` turns `warp`, `open_screen`, `start_dialogue` into state.
  - **Dialogue trees: new pure `ConversationWalker`** driving the real `DialogueRunner` (Dialogue.hpp:93-137): `Start`, `Advance` until `Options()`, then one branch per `Choose(i)`, covering choices whose `if` holds and `present` (while `Presenting()`, options are the game's `Presentables::list`). Each branch restores and replays its prefix; stops at 12 choices or a repeated (line, state), which ends hub loops. Needs `GameRuleSet::Dialogues()` (member at ContentTools.hpp:47).
  - **Reduction and cap:** collapse steps that add only atoms nobody reads negatively; branch on steps touching `not_flag`/`not` atoms or `Use::NONE` kinds; cap 20,000, reported not failed. Prototype: 226 states; LP's `hand_over` is non-monotone, so more.
- **Rules and their messages** (file and field first):
  - `story.json: situation "x": when[0]: unknown condition "flg"` (from Rules)
  - `story.json: situation "x": after: no situation "y"` / `…: after: a cycle x -> y -> x`
  - `story.json: situation "x" (main quest): can never be reached` (error; warning for side quests)
  - `story.json: quest "the_finals": no end can be reached`
  - `story.json: situation "x": holds at the start of a new game` (warning)
  - `clues.json: clue "ta_handed_over_card": lost if NPC 119 (Chief) on StartLab gives StudentCard before NPC 101 (TA0)…` (warning, one per lockout)
  - `story.json: situation "x": can hold before its "after"` (warning: `after` is stricter than the content)
  - `npcs.json: NPC 101: flagOnInteract does nothing without sightRange` (warning)
  - `npcs.json: NPC 141: then[0]: set_flag: "questoned_office_guard" is not in story.json flags; did you mean "questioned_office_guard"?` (`ClosestName`, ContentTools.hpp:98); error with `"strictFlags": true`.
- `GameDefinition::CheckStory` keeps game-specific checks.

### 3.7 Testing a situation with play scripts

`PlayScriptFor` replays, as `do`, the effects of each step on the search's shortest path (minus `warp`, `open_screen`, `start_dialogue`, `shop`). Those flags fire triggers that open dialogues (accusation.play:25-30 needs three Z after one `do`), so a new command `settle [max N]` presses Z until `OVERWORLD`. Then it warps to the first `connections.txt` entrance of the next steps' map and checks `modules.story.reached` (the snapshot has every module). For `seal_explained`:

```
do [{"set_flag": "took_case_file"}]
settle max 300
do [{"give_item": "StudentCard"}, {"set_flag": "received_notebook"}]
settle max 300
do [{"set_flag": ["treeblock1_cleared", "roadblock_cleared"]}, {"set_flag": "examined_exam_folder"}, {"set_flag": "questioned_exam_clerk"}]
settle max 300
expect modules.story.reached ["case_assigned", "sent_to_ntut", "on_campus", "folder_examined", "clerk_questioned"]
warp ExamOffice X Y
```

CI: `--story-scripts DIR` generates one per situation, run under xvfb on Linux ("story parity"); not committed, so no drift.

### 3.8 Editing dialogue trees on the same canvas

Boxes per node (first line, `then` badge); edges for `goto`, choices (text, `if` badge) and dashed `present` (names from `Rules::Names(Presentables::topic)`); a start pseudo-node with condition badges; hub loops drawn as back-edges. `DialogueEditor` (pure): `AddNode`, `RenameNode` (rewrites `goto`/`present`/`start` in one undo step), `SetLines`, `AddChoice`, `Link`, `SetPresent`, `SetStart`; `if`/`then` via RuleForm. Validation: `DialogueLibrary::Define` errors plus "unreachable node" warning. Inline NPC dialogue is B's.

---

## 4. Phased steps (each is one branch and one PR, with tests, a CLAUDE.md update and a play-test)

Branch names are proposals; the lead maps them onto roadmap phases: `phaseC1/story-index`, `phaseC2/story-search`, `phaseC3/kind-metadata`, `phaseC4/story-module`, `phaseC5/story-scripts`, `phaseC6/rule-form`, `phaseC7/story-view`, `phaseC8/story-edit`, `phaseC9/dialogue-canvas`, `phaseC10/story-pane`.

New test files, each added to `TEST_FILES` in engine/files.cmake: `StoryIndexTest.cpp` (C1), `StorySearchTest.cpp` (C2), `StoryTest.cpp` (C4), `StoryScriptTest.cpp` (C5), `RuleFormTest.cpp` (C6), `StoryGraphTest.cpp`, `StoryLayoutTest.cpp`, `StoryViewerModelTest.cpp` (C7), `DialogueEditorTest.cpp` (C9). Everything else goes in existing files. Trigger tests go in `RulesTest.cpp`, where the `TriggersTest.*` cases already live. Play-script parsing and the runner go in `PlaytestTest.cpp`. Lost Property tests go in `LostPropertyTest.cpp`, its own program (tests/CMakeLists.txt:37). Expected ctest totals below start from today's 409. They assume each phase merges in order and that the `LostPropertyTests` cases are counted, as they are today.

**C1: a correct story report and StoryIndex** (M, 2-3 days, `phaseC1/story-index`). Useful on its own and touches no UI. New `engine/include/StoryIndex.hpp`, `engine/src/StoryIndex.cpp`, `StoryRef.hpp/.cpp` (all added to `engine/files.cmake`). `ContentTools::StoryReport` is rebuilt on `StoryIndex`. `GameDefinition::AddStoryUses` gets an empty default; DetectiveGame uses it for case.json. Fixes for §1.3 items 1-7: `flagOnInteract` counted only with sight, plus a "Does nothing" section listing the 13; `looks` walked; NPC → tree edges; every trigger shown with its event fields; Mermaid `#quot;`; "set but never read" only for topics that have a READS kind. Tests in `tests/ContentToolsTest.cpp`: `StoryReportCountsFlagOnInteractOnlyWithSight`, `StoryReportLinksNpcToItsDialogueTree` (NPC 140 → `professor`), `StoryReportReadsTheCaseProof` (`red_ink`), `StoryReportShowsEveryTrigger` (19), `StoryReportMermaidHasNoInnerQuotes`; the existing `StoryReportFollowsFlagsAndClues` still holds. Also `tests/LostPropertyTest.cpp: StoryReportReadsLooks` and a new `tests/StoryIndexTest.cpp`: `RefsRoundTrip`, `RefsResolveToFileAndPointer`. Verification: `--story-report` goes from 19 to 6 `flagOnInteract` setters; "set but never read" goes from 9 clues and 1 screen to 8 clues and no screen; ctest 417 pass (409 + 8); no schema change. Removing the 13 dead fields from `npcs.json` would be a separate owner-approved commit.

**C2: order-aware search in `--check`** (L, 5-6 days, `phaseC2/story-search`).
- **Code:**
  - New `StorySearch.hpp/.cpp` with the pure `ConversationWalker` inside.
  - `GameContext::RestoreFlags` and a `FlagsGuard`.
  - `GameRuleSet(ActionScreen*)` and `GameRuleSet::Dialogues()`.
  - The `--check` integration: a lockout becomes a warning naming the file and field.
- **Tests in the new `tests/StorySearchTest.cpp`.** The detector is proven on fixtures (`tests/MapFixture.hpp` `Fixture f`, with `f.Map`/`f.Data` as in StoryReachTest.cpp:16-31), not on the live bug:
  - `DetectsALockoutInAFixture`. Fixture: map `T` with NPC 103 (`then: if not_flag got_key -> add_clue early`) and NPC 105 (`then: set_flag got_key`). Expects one lockout naming clue `early` and NPC 105.
  - `NoLockoutWhenOrderDoesNotMatter`: the same fixture without the `not_flag`.
  - `MonotoneFixtureHasOneEnd`.
  - `CapIsReportedNotFailed` (cap 5).
  - `ConversationWalkerTriesEveryChoiceAndPresent`. The fixture dialogue `ask` from StoryReachTest has two choices and a `present`. Expects the flags `asked` and clue `answer` in some end, and `never` in none (its `if` needs `far`).
  - `FlagsAreRestoredAfterTheSearch`: `GameFlags::Flags` is unchanged afterwards.
- **Tests on real data,** independent of the TA bug:
  - `ProofIsReachableInEveryEnd`: `sealed_by_professor` and `red_ink` are reachable in every end state.
  - `RunsUnderOneSecond` (Debug).
  - `LostPropertyTest.SearchHandlesHandOver`.
- **The live TA lockout.** No existing test counts the real warnings: `ContentToolsTest.WarningsAreReportedButDontFail` (tests/ContentToolsTest.cpp:22-33) checks a fixture's warnings and `CheckAll().empty()`. C2 adds one real-data test, `StorySearchTest.FinalsLockoutsAreTheKnownOnes`. It runs the search on Resources and compares the lockout clues with a known list written in the test, today `{"ta_handed_over_card"}`. Any new lockout fails it. When the owner fixes NPC 101 or `first_clue`, that same commit empties the list, and CLAUDE.md and CONTENT.md go from 10 warnings back to 9.
- **Verification:**
  - `RPGEngine --check` exits 0, prints `OK: no problems (10 warnings)`, and one of the warnings names `ta_handed_over_card`.
  - `ctest`: 427 pass (417 + 10: 6 fixture tests, 3 real-data tests and the Lost Property test).
- **C2b (optional, M, 2-3 days, `phaseC2b/flags-in-context`):** move flags from the global `GameFlags::Flags` into `GameContext`. Touches SaveSystem.hpp:158 and :282 and 6 test files. The search then needs no `FlagsGuard`. Not a prerequisite for anything.

**C3: typed metadata and name sources** (M, 3-4 days, `phaseC3/kind-metadata`).
- **Code:**
  - `ArgSpec`, `Rules::AddNames/Names/DescribeEvent`.
  - `KindProperties` emits types (ContentTools.cpp:219-227), and event fields are typed (:314).
  - All 20 `Describe` calls are given a spec in this one step, along with every event (7 from the engine, plus `ClueAdded`, `Accused`, `HandedOver`). Two reasons: the engine builds with `-Wall -Wextra -pedantic` (CMakeLists.txt:58, :88, :98), and GCC's `-Wmissing-field-initializers` may warn on initialisers that leave out the new member, which would break "no new warnings".
  - Regenerate with `RPGEngine --schema Resources/schemas`.
- **Tests:**
  - `ContentToolsTest.EveryKindHasATypedArgument`
  - `ContentToolsTest.EveryEventIsDescribed`
  - `ContentToolsTest.SchemaTypesFollowArgSpec` (`has_item` is an anyOf; `case_outcome` is an enum; no names from data files)
  - `RulesTest.NameSourcesListKnownNames`
  - `LostPropertyTest.PersonNamesComeFromLostJson`
  - `CommittedSchemasMatchTheRules` passes after regeneration.
- **Verification:**
  - The build shows no new warnings.
  - `ctest`: 432.
  - `git diff --stat Resources/schemas` shows only the three rule-based schemas (npcs, triggers, dialogues).

**C4: `story.json` and the Story module** (L, 5 days, `phaseC4/story-module`).
- **Code:**
  - `Story.hpp/.cpp` and the SetUpGame wiring.
  - `App` calls `Update` and `CatchUp`.
  - StoryReach handles situations, and StoryIndex reads `story.json`.
  - `StorySchema` added to `AllSchemas`; the flag registry checks.
  - *The Finals* `story.json` (§3.1).
  - Regenerate the schemas, which adds `story.schema.json`.
- **Tests in the new `tests/StoryTest.cpp`:** `ReachedWhenConditionsHoldAndAfterReached`, `LatchesAndEmitsOnce`, `SavesReachedAsAModule`, `MissingSectionCatchesUpSilently`, `UnknownIdsAreDroppedOnLoad`, `ErrorsNameFileAndField`, `CycleInAfterIsAnError`.
- **Tests in existing files:**
  - In `tests/RulesTest.cpp`: `RulesTest.SituationConditionChecksTheId` and `TriggersTest.SituationReachedTriggersFire`, next to the existing `TriggersTest` cases.
  - `StoryReachTest.EveryMainSituationOfTheFinalsIsReachable`
  - `DataConsistencyTest.StoryIsValid`
- **Play script** `tests/play/story.play`: new game, take a case file, `expect modules.story.reached ["case_assigned"]`.
- **Verification:**
  - `ctest`: 443.
  - Every `tests/play/*.play` prints PASSED with `--hidden`, and `first_case.play` is unchanged.
  - `--check` reports no new problems.

**C5: situation play scripts** (S, 1-2 days, `phaseC5/story-scripts`).
- **Code:** `StoryScript.hpp/.cpp`; the `settle` command in PlayScript.cpp and Playtest; `--story-script SITUATION [--out FILE]` and `--story-scripts DIR`.
- **Tests:**
  - In `tests/PlaytestTest.cpp`, which tests both PlayScript parsing and the runner: `PlaytestTest.SettleParses` and `PlaytestTest.SettleDismissesDialogues`.
  - In the new `tests/StoryScriptTest.cpp`: `SealExplainedScriptSetsItsPath`.
- **CI:** a Linux step generates the scripts into `playtest-story/` and runs them under xvfb.
- **Verification:**
  - Locally, `RPGEngine --story-scripts $S/story && for s in $S/story/*.play; do RPGEngine --script $s --hidden --out $S/run; done` prints 14 PASSED.
  - `ctest`: 446.

**C6: RuleForm, KindCatalog and RuleFormWidget** (M, 4 days, `phaseC6/rule-form`).
- **Code:** `RuleForm.hpp/.cpp`, `KindCatalog` (pure), `RuleFormWidget.hpp/.cpp` (ImGui).
- **Tests in the new `tests/RuleFormTest.cpp`:**
  - `RoundTripsEveryRuleInTheFinals`: every conditions/effects value in npcs, dialogues, triggers, case and story gives `Value() == input`.
  - `AddUsesTheSpecDefault`
  - `WrapInNotAndIfThenElse`
  - `ErrorsMatchCheckText`
  - `CatalogListsKnownClues`
  - `LostPropertyTest.HoldsOffersPersonsInLostProperty`
- **On-screen check** (from a scratch folder): `RPGEngine --story-view --select npc:101#/then --screenshot form.png` exits 0. The PNG shows one `if` row with `not_flag met_ta1` and `not has_item StudentCard`, and two effect rows (`give_item StudentCard`, `set_flag met_ta1`). Read the PNG to confirm.
- **Verification:** `ctest`: 452.

**C7: the story view, read-only** (L, 6-8 days, `phaseC7/story-view`).
- **Code:** `StoryGraph`, `StoryLayout`, `StoryViewerModel` (pure), `StoryViewer` (ImGui), `--story-view`. Without `story.json` it shows the derived view. "Open in VS Code" runs `code -g file:line` from the ref's pointer, via B's `JsonDocument::LineOf`.
- **Tests:**
  - `StoryGraphTest.FinalsHasItsSituationsAndSteps`: 14 situation nodes, 2 quests, 14 `after` edges for the §3.1 file.
  - `StoryLayoutTest.AfterOrdersColumns`: 7 columns. Column 0 holds `case_assigned` and the two situations with no `after`, `card_from_ta` and `boss_confronted` (drawn in the `the_gang` quest's lane); column 3 holds `folder_examined`, `clerk_questioned`, `ink_on_the_desk`, `professor_questioned`, `not_enough` and `wrong_one`; column 6 is `solved`.
  - `StoryLayoutTest.IsDeterministic`: the same cells on two runs and with situations shuffled in the file.
  - `StoryViewerModelTest.SelectingARefShowsItsUses`: `flag:questioned_professor` lists exactly 3 uses (dialogues.json ×2, case.json ×1) plus the situation.
  - `StoryViewerModelTest.BadgesComeFromStoryReach`: all 14 reachable; with the fixture's unreachable map, its situation gets a badge.
- **Verification:**
  - From a scratch folder, `RPGEngine --story-view --screenshot finals.png` exits 0 and draws 14 blocks in 7 columns with 0 problems in the problems panel.
  - `RPGENGINE_RESOURCE_DIR=build/games/sample/Resources RPGEngineSample --story-view --screenshot sample.png` exits 0 and draws the derived view: flag `helped`, item `Axe`, dialogue `cook`.
  - CI uploads both PNGs as `storyview-linux`.
  - `ctest`: 457.

**C8: editing in the graph** (L, 6-8 days, `phaseC8/story-edit`; needs B's JSON layer).
- **Code:** edit `when` and `after`; create a `SituationReached` trigger from a block; edit steps' conditions and effects with RuleForm; create a flag (registry entry plus first use); rename a flag across every file in one undo step.
- **Tests in `StoryViewerModelTest`:**
  - `RenameFlagChangesEveryFileInOneStep`: on a fixture copy, renaming `questioned_professor` changes exactly dialogues.json, case.json and story.json. One `Undo` restores all three byte for byte.
  - `RefusesWhenAFileChangedOutside`
  - `NewTriggerIsValidJson`: the new entry passes `Triggers::Define` without errors.
- **Verification:**
  - `ctest`: 460.
  - Manual check on a copy (`cp -r Resources $S/res`):
    1. In `RPGENGINE_RESOURCE_DIR=$S/res RPGEngine --story-view`, rename `questioned_professor`.
    2. `diff -rq Resources $S/res` lists exactly 3 files.
    3. `RPGENGINE_RESOURCE_DIR=$S/res RPGEngine --check` exits 0.
    4. After Ctrl+Z, `diff -rq` prints nothing.
  - A `--screenshot` with `--select situation:seal_explained` shows the block's `when` form.

**C9: dialogue trees on the canvas** (L, 5-6 days, `phaseC9/dialogue-canvas`).
- **Code:** `DialogueGraph` and `DialogueEditor` (pure), reusing the canvas.
- **Tests in the new `tests/DialogueEditorTest.cpp`:**
  - `RenameNodeRewritesGotosAndPresent`: renaming `exam_clerk`'s `ask` rewrites its 7 `goto` references.
  - `UnreachableNodeIsWarned`
  - `ExamClerkRoundTrips`
- **Verification:**
  - `RPGEngine --story-view --select dialogue:exam_clerk --screenshot clerk.png` shows 8 nodes and the start pseudo-node.
  - `ctest`: 463.

**C10: story pane for A's overlay** (S, 1-2 days, `phaseC10/story-pane`). `StoryStatus StoryStatusNow(const Story&, const Rules&, const GameContext&)`: reached situations, next candidates with `RuleForm::Explain`, and "set up" buttons that call `App::Do` (AppPlaytest.cpp:114-122).
- **Test:** `StoryTest.StatusExplainsWhatIsMissing`.
- **Verification:** `ctest`: 464.

Total about 39-50 days (C2b adds 2-3 if wanted). C1 → C2 → C4 → C5 depend on each other in that order. C3 must come before C6. C7 needs C1 (and C4 for the situation view). C8 needs C6, C7 and B's JSON layer.

---

## 5. Risks and mitigations

| Risk | Mitigation |
|---|---|
| Two sources of truth (`story.json` against content) | No effects in `story.json`; `--check` requires every name in a `when` to be set somewhere and every `after` to be consistent; renames run across all files in one step |
| Engine/game leaks | Topics, Presentables and `Rules::Names` carry every game word; a `ContentToolsTest` grep of `engine/` for `\bclue\b|\bsuspect\b|\bnotebook\b` in new files; the sample game runs with no `story.json` |
| State search performance and global flags | Reduction plus a cap; 226 states measured (Python prototype, simplified semantics: the C++ version uses `Rules::Run` and `DialogueRunner`, so the numbers will differ); a timing test; the cap is reported, never a failure. Flags are a process global: `FlagsGuard` restores them, and the search stays single-threaded (C2b removes the global). |
| Save compatibility | One additive section; unknown ids dropped; silent `CatchUp`. **Renaming a flag breaks old saves** (flags are stored by name): the editor offers rename only together with a `"was": ["old"]` alias in the registry, applied when a save loads (a test in `SaveSystemTest`), or refuses once a release exists (owner decision) |
| UI scale with large stories | Group by quest, filters, collapsing; the layout is O(V+E) plus a few barycentre passes; today 14 situations and ~60 things |
| Writing to the wrong Resources | The sample's source has only `data/` and `maps/` (its `--check` fails there). Read images from the build copy, write data only to the source tree (`RPGENGINE_RESOURCE_DIR=games/<g>/Resources`, as CLAUDE.md says for Lost Property) |
| Schema merge conflicts | C3, C4 and B's NPC `name` field all regenerate `Resources/schemas`; merge in order and regenerate at each merge |
| Tests that match report text | Each C1 test checks one fact and not the whole table |

---

## 6. Fit with CLAUDE.md and DETECTIVE_PLAN, and which docs change

- **Engine and game:** `Story`, `StoryIndex`, `StorySearch`, `RuleForm` and the viewer are engine code and never name clue, suspect or case. Games contribute through `KindInfo` topics, `Rules::AddNames`, `Presentables::topic`, `GameDefinition::AddStoryUses/CheckStory`. Sketches for each game: detective `case_assigned` with `has_clue`/`case_outcome`; Lost Property `everyone_served: {"served": 4}` and `stationmaster_helped: {"has_something": "stationmaster"}`; the sample has no file (an optional one-situation `cook_helped: {"flag": "helped"}`).
- **Rules:** pure classes take a `GameContext&` (`Story::Update`). New files go in `engine/files.cmake`. Every new kind gets AddCondition/AddEvent, Describe with topic and use, a RulesTest case and `--schema` regeneration. Saves: additive, so no bump. Safe writes: only through B's layer (SafeFile, backup, refuse outside changes). No change to PTSD/. No new dependency.
- **Owner decisions this would overturn or set:** the node editor (improvements brief :217); `after` gating the runtime; the flag alias mechanism. The rest of the deferred list (DETECTIVE_PLAN.md:64-68) is untouched.
- **Docs to update:**
  - CLAUDE.md §3: Story, StoryIndex, StorySearch, RuleForm, StoryViewer; corrected story-report text; while there, `sight` → `sightRange` (:93) and the test count (409).
  - CLAUDE.md §4 rows: "A milestone in the story", "A flag's description".
  - CLAUDE.md §6 roadmap.
  - CONTENT.md: tools table (:13), new recipes, and the "Before you commit" lines (:402-406).
  - DETECTIVE_PLAN.md content tools (:272-278): the report has evolved, and the story pane feeds the developer panel. The phase table.
  - README roadmap.
  - The `main.cpp:38` help text, which says `--schema` writes only npcs and triggers (it writes 6).

---

## 7. The two kinds of authors

| | The owner (JSON, VS Code, git, CLI) | Non-programmers (never see JSON or ids) |
|---|---|---|
| Truth | JSON files, edited by hand; `story.schema.json` autocompletion | The same JSON, written only by the editor (B's layer) |
| The graph | Read-only view plus validator; "open in VS Code" at the field | Full editing: blocks, conditions, flags, dialogue trees |
| Flag registry | Optional; undeclared flags are warnings | `"strictFlags": true` by default; flags created only through the picker, with descriptions |
| Errors | `--check` words, `file: field: problem` | The same checks shown at the field, with names instead of ids ("Officer at the exam office" not `NPC 141`, using B's NPC names) and no pointers; "Advanced: JSON" hidden |
| Ids | Typed by hand | Generated from titles (`seal_explained`); renames list every use and need a confirmation |
| Phases needed | C1, C2, C4, C5, C7 (C3 nice to have) | All of them: C3, C6, C8 and C9 are mandatory and move ahead of C7's polish |

The design works under either answer. Only the order of phases and two defaults (strict flags, a JSON fallback) change.

**Questions for the owner:**
1. Will people who never open JSON author stories? If not, C6, C8 and C9 can wait.
2. Should `after` stop a situation from being reached before its predecessors (a runtime gate), or only order the picture and be checked?

---

## 8. Interfaces with A and B

**From B:**
- A JSON document layer: `JsonDocument::Open(path, error)`, `Value()`, `LineOf(json_pointer)`, `Replace(pointer, json, error)`, `Insert(arrayPointer, index, json, error)`, `Remove(pointer, error)`. Writes are text-preserving: re-parse and compare, SafeFile, backup before the first change, refuse a file changed outside, keep `$schema` and line endings.
- An `EditSession` (`Begin(label)`, `Commit`, `Undo`, `Redo`) that spans several documents, for renames, plus change notifications so StoryIndex can be rebuilt (~0.15 s measured for the whole report).
- An `EditorPanel` interface in the shell for `StoryPanel`/`DialoguePanel`.
- Map navigation `Select(StoryRef)` for `npc:`, `zone:` and `map:…@x,y`.
- `LaunchPlay(scriptText, name)`.
- NPC display names.

**To B:**
- The picker for the NPC inspector (`visibleIf`, `looks[].if`, `dialogue[].if`, `then`). Final signature: `bool RuleFormWidget::Draw(RuleForm& form, const KindCatalog& catalog)` (§3.4). B builds `RuleForm(rules, Mode, value, where)` and `KindCatalog(rules)` from `ContentTools::GameRuleSet::Get()`, plus `catalog.AddNames("flag", …)` from StoryIndex. When `Draw` returns true, B writes `form.Value()` through its `JsonDocument` at the field's pointer.
- The `StoryRef` grammar.
- Flag names: `Story::Flags()` plus StoryIndex.
- `PlayScriptFor(situation)`.

**To A:** the C10 pane contents (`StoryStatusNow`). A owns the overlay and keeps it out of screenshots. Nothing in C changes rendering.

**Where I depart from the brief** (proposed by me, not settled):
1. No `enter_situation` effect (§3.3).
2. Behaviour on reaching a situation goes in `triggers.json` (`on: SituationReached`), not in `story.json`.
3. No flag `default`.
