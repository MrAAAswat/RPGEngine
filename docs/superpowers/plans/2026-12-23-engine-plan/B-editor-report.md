# Analyst B: map creation UX and NPC authoring in the editor

Labels: **V** = Verified (I ran it or measured it), **R** = Read in the code (file:line), **I** = Inferred. All runs were from `analysis\B\`, editing only a copy of `Resources/` (`analysis\B\res`, via `RPGENGINE_RESOURCE_DIR`). I changed nothing in the repo (`git status` clean afterwards) and ran no `cmake --build`. Environment: i5-11300H, 40 GB RAM. The game's GL context reported "Intel(R) Iris(R) Xe Graphics, 4.1.0 - Build 31.0.101.5333" (play log), even though an RTX 3050 is also installed. Debug MinGW build in `build/`. Two other analysts were running at the same time, so the timings are noisy: my two runs of the same benchmark differ by up to 25%.

## 1. Current state

### 1.1 What the editor is today

- **Tools** (R): `MapEditPanel::Tool { SELECT, PLACE, WALLS, GROUND, WARP }` (MapEditPanel.hpp:16). There is no zone tool and no NPC inspector. When an NPC is selected, the panel shows only its label, its cell, notes about patrolling or wandering, **Delete**, and (for props) **Wall green** (MapEditPanel.cpp:154-181).
- **Keyboard** (R): Esc, Ctrl+Z/Ctrl+Shift+Z/Ctrl+Y and Delete, nothing else (MapEditPanel.cpp:242-261).
- **Place** (R): the Place list offers props, NPCs and items, sorted by id and filtered by text (MapEditor.hpp:20-21, MapEditPanel.cpp:66-92). The list has no categories. It opens on `3 PROP_POKECENTER, 4 WOODEN_HOUSE...` (V, screenshot `shots/ntut_place_npc137.png`).
- **NPC labels** (R): an NPC has no name, so its label is the opening line or `(dialogue ID)` (MapCatalog.cpp:235-237). Examples seen: "137 (dialogue night_student)" and "145 Attendance sheets, all over the floor." (V, screenshots).
- **New entries** (R): forms exist only for props and tiles (`AssetForm`, AssetRegistry.hpp:10-23), with ids 600-899 (`FIRST_ID`/`LAST_ID`, :25). The user has to copy a picture into the folder by hand: "copy the PNG into %s, then Refresh" (MapForms.cpp:145).
- **NPC copies** (R): `NpcNote` treats one id in two places as "two copies of one person" (MapEditor.hpp:46-49). `PlacesOf` scans every map's props CSV (MapViewerModel.cpp:629-640).
- **Zones** (V, `shots/class_edit_zone.png`; R MapPreview.cpp:316-317, MapViewerModel.cpp:250-251): zones are drawn and named in the hover text, but they can't be selected or edited.
- **Rules** (R): the editor has none. `MapCatalog` keeps `visibleIf` as raw JSON (MapCatalog.hpp:25), and the preview ignores `looks` and `visibleIf`. It draws the base texture and adds an `NPC_COND` marker (MapPreview.cpp:263-276).
- **Writes** (R): map CSVs go through `MapDocument` + `SafeFile::Replace`, which compares the file with what was read just before renaming the temp file over it (`SafeFile::Replace`, SafeFile.cpp:18-50). There is a backup before each file's first change (MapViewerModel.cpp:313-357). Undo goes back through both layers in order (`Edits::order`, :288-309, :408-427). props/tiles.json are written as text by `AssetRegistry::Write`, which re-parses the result and compares (AssetRegistry.cpp:156-189). `connections.txt` writes are **not** in undo (MapViewerModel.cpp:614-627; spec line 74).
- **Windows** (R): ImGui docking is on (PTSD/src/Core/Context.cpp:91), but the viewer opts out with `ImGuiWindowFlags_NoDocking` (MapViewer.cpp:186) and saves no layout (`IniFilename = nullptr`, :72).

### 1.2 Step counts (Q1)

I counted the steps against the real UI and files. "Typed identifiers" means ids, kind names, flag names and texture names the author has to type exactly.

| Task | Steps | Tools / files opened | Typed identifiers |
|---|---|---|---|
| **W1. New character who sets a quest flag** (appears after `took_case_file`, says one thing, then sets `questioned_janitor` and says another): (1) copy `Janitor_Down/_Up/_Left/_Right.png` into `Resources/npcs/`; (2) find a free id: `--map-palette`, open the 2048x5076 `palette.png` and read the "FREE IDS" line (MapRender.cpp:521-543; V, the command prints no free ids); (3) open `npcs.json`; (4) type the entry; (5) save; (6) `RPGEngine --check`; (7) `--map-view NTUT --edit`; (8) type `147` in search; (9) click it; (10) click the cell; (11) to try it, play the case up to `took_case_file`. A `.play` script can't hand over, because it ignores the keyboard and quits at the end (main.cpp:206-207, PlayScript.hpp:22). | **10 + play-through** | file manager, terminal ×2, PNG viewer, VS Code, editor. **1 JSON file + 1 PNG.** | id ×2, texture ×1, flag names ×3 (2 distinct, with no list to pick from), kinds `flag` ×2 and `set_flag`, plus keys `visibleIf`, `dialogue`, `if`, `lines`, `then` |
| **W1'. Give an NPC that is already placed a flag**: select it (the panel shows only its label: R MapEditPanel.cpp:155-162), open `npcs.json`, search for the id, edit, save, `--check` | 6 | VS Code, terminal | id, flag, kind |
| **W2. Existing prop**: open the editor, search (optional), click the list entry, click a cell, optionally **Wall green** | 4-5 | editor only | none |
| **W3. New prop from a new picture**: copy the PNG into `props/`, then **+ New prop...**, choose the picture, type a name, choose a kind, drag the position, Save (the prop is now in hand), click a cell | 8 | file manager, editor | name only |
| **W4a. Interactive prop as an NPC** (CONTENT.md "Something to examine"): copy `<Name>_Down.png` into `npcs/`, open `npcs.json`, type the entry with `visualOffsetY -16` and `zIndex 0.9`, save, `--check`, then search, click and click in the editor | 8 | 3 tools, 1 JSON | id ×2, texture, 2 numbers to remember, kinds |
| **W4b. Interactive prop through `PropExamined`**: place the prop (3 steps), hover to read x,y, open `triggers.json`, type `id/on/map/x/y/then`, save, `--check` | 8 | 3 tools, 1 JSON | trigger id, event name, map name, x, y, kinds |
| **W5. Paint tiles**: Ground, pick a tile, drag | 3 | editor | none |

So props and tiles are already done from the GUI, but **characters and quest flags are not**. They need about 10 steps across 4-5 tools and 10+ typed identifiers. W4b also breaks silently if the prop is moved later: `MapEditor.cpp` and `MapEditPanel.cpp` contain no "trigger" or "zone" (V, grep), so moving the desk at Class12F 1,1, which the `professors_desk` trigger names by x,y (triggers.json:254-260), gives no warning. (`NamesOfCells` counts such triggers only to stop the map from growing: MapChecks.cpp:373-377.)

### 1.3 Edit latency (Q5)

**Method (V).** I compiled `analysis\B\bench\bench.cpp` against the existing `build/libRPGEngineCore.a` and the detective game's objects (`g++` plus the link line from `build/tests/.../linkLibs.rsp`; no CMake configure, nothing in the repo). It calls the real `MapViewerModel::Open/Do/Undo/Poll` with the viewer's options (`legend=false`, `walls=true`) on the copied Resources. The edit is a one-cell wall stroke through `MapEditor::PaintWalls` and `Do`, then `Undo`, 10 times per map. It also times the parts separately. Command: `bench.exe <res> <mapview> MAP 10`.

| Map (scene) | Picture | Do (median / max), run 1 | Do, run 2 | Undo median | Poll → Rebuild without a write |
|---|---|---|---|---|---|
| StartLab (13x13, 163 sprites) | 220x220 (0.2 MB) | 67.9 / 82.8 ms | 39.4 / 63.2 | 40.8-66.8 | 47.7 |
| level (56x37, 2317 sprites) | 907x603 (2.2 MB) | 126.3 / 165.4 | 146.4 / 179.6 | 138.7-147.2 | 102.6 |
| NTUT (50x67, 3702 sprites) | 827x1214 (4.0 MB) | 183.6 / 205.0 | 138.4 / 227.2 | 141.1-189.2 | 129.3 |

Breakdown on NTUT, medians from run 2: `MapCatalog::Load` 11.2 ms, `MapPreview::Build` 50.9 ms (warm images) or 73.1 ms (cold), `MapSet + NamesOfCells` 8.0, `MapPreview::Render` 49.7, `ReadWarps` 0.2, `PlacesOf` 4.3 (called on every NPC place or delete). The other ~9 ms is the second parse of the 4 data files (`IsWholeJson`, MapViewerModel.cpp:123-124, then `MapCatalog::Load` at :126), file times read twice, `ColorGrade::Load` and the write itself. After that comes the `glTexImage2D` upload of the whole 4 MB picture (MapViewer.cpp:169-177). I couldn't time the upload without a GL timer (I: a few ms on this GPU, more on llvmpipe).

The same pipeline as a process (V, `Measure-Command`, 3 runs each, which includes ~0.13 s of startup measured with `--map-text StartLab`):

| Command | Time |
|---|---|
| `--map-image StartLab` | 0.155-0.177 s |
| `--map-image level` | 0.355-0.359 s |
| `--map-image NTUT` | 0.484-0.518 s |
| `--map-view NTUT --screenshot` | 0.748-0.760 s |
| `--map-view StartLab --screenshot` | 0.570-0.658 s |

**Previews already run at frame rate (R).** The ghost, the stroke, the move preview and the footprints are drawn on top with ImGui every frame, with no rebuild (MapViewer.cpp:396-489). Only a commit (click, release, drop, undo) pays the rebuild. Outside saves (from VS Code) are noticed after up to 300 ms (`POLL_MS`, MapViewer.cpp:18), then one rebuild.

**Budget.** Hover, ghost, stroke and drag: ≤ 16.7 ms per frame (met today). Commit-to-picture: ≤ 100 ms p95 on NTUT in Debug, and ≤ 250 ms p95 on a 200x200 map (`NewMaps::MAX_SIDE`, NewMap.hpp:14). **NTUT fails today** (median 138-184 ms, max 205-227); level is borderline; StartLab passes. Debug inflates STL-heavy code a lot. Release would probably be 3-5x faster (I, not measured: building one would need a new build tree). Section 4, step B6, sets the CPU work and the requirement for A.

### 1.4 Facts not in the brief, and corrections

1. **Map sizes** (V): NTUT is **50x67** and level **56x37**, not 50x66 and 56x36. Their CSVs have no newline at the end, so `wc -l` counts one line short (`grep -c .` gives 67 and 37; the benchmark's `Scene` says 50 x 67).
2. **NPC.cpp** (R): lines :80 and :118 are `SetVisible(false)`; only :85 and :121 are `SetVisible(true)`. (This is for A.)
3. **Stale spec** (R): the 2026-12-19 spec is out of date. Line 24 says "Not here: new NPCs or items" and line 77 says "Not built: Move". HEAD `fbd5105` places existing NPCs and items and has Move, and did not touch the spec (`git show --stat HEAD`). *Creating* NPC entries still doesn't exist.
4. **Stale CLAUDE.md note** (R): CLAUDE.md:235 says "The filing cabinet (prop 89) has no interaction". `triggers.json` has `exam_office_cabinets` (`PropExamined`, prop 89, :199-207).
5. **One-window lock** (R): `ViewerProcessAlive` accepts only exe names starting with "RPGEngine" (MapViewerModel.cpp:737). A **LostProperty** viewer therefore never holds the lock, so two LostProperty editors can edit the same files at once.
6. **LostProperty build copy** (R): the build copies LostProperty's Resources into the build folder on every build (games/lost_property/CMakeLists.txt:14-17). Editing without `RPGENGINE_RESOURCE_DIR` edits that copy, and the next build overwrites it. The editor gives no warning; CLAUDE.md only documents the variable. **RPGEngineSample is worse** (R, games/sample/CMakeLists.txt:10-20). Its build also copies its Resources into the build folder, together with the main game's `UI`, `player`, `tiles`, `props`, `npcs` and `items`. Its source folder holds only `data/` and `maps/` (V, `ls`). So:
   - without the variable, the editor edits a copy that the next build overwrites;
   - with `RPGENGINE_RESOURCE_DIR=games/sample/Resources`, it edits the right files but can't draw them, because every image is missing.
7. **Dead `flagOnInteract`** (V): 13 NPCs have a non-empty `flagOnInteract` but no `sightRange` (101, 103, 106, 107, 110, 113, 116-118, 124, 136, 138, 139). For them it does nothing: it is read only for sight NPCs (NPC.cpp:100-104, :404).
8. **Ignored field** (V): NPC 114 still has a pre-phase-4 `"flags"` field, which is silently ignored. `OLD_FIELDS` doesn't list it (NpcRules.cpp:6-10), and the npc schema has no `additionalProperties: false` at the NPC level (V, schema inspection).
9. **Copies used as crowds** (V): copies are used as crowds and templates, not just as one person in two places: 132 ×9 on `level`, 145 ×3 in ExamOffice, 101 in 4 maps, 103 and 106 ×3. Only one NPC constant remains (`NPC_TA1 = 101`, GameConfig.hpp:40, used at MapGenerator.cpp:450-454), and one trigger names an NPC id (`"npc": 101`, triggers.json:21).
10. **Formatting** (V, `bench/dumpcheck.exe`): `npcs.json`, `triggers.json`, `dialogues.json` and `items.json` come back **byte-identical** from `nlohmann::ordered_json::dump(2)` once CRLF is put back (npcs.json is CRLF; zones.json is LF). `zones.json`, `props.json` and `tiles.json` do not (a whole-file reformat would turn tiles.json's 37 lines into 228 and props.json's 1099 into 1324), and neither do the sample game's one-line files.
11. **Warning noise** (V, play log): the "NPC as prop" route logs 3 warnings per instance at load ("base frame missing ... CaseFile_Up/Left/Right", NPC.cpp:292).
12. **Rules are cheap** (V): `GameRuleSet` builds in 2.7-4.2 ms and `CheckNpcs(npcs.json)` takes 0.6-1.2 ms, so checking on every keystroke is affordable.
13. **Test count** (V): there are 409 tests now (`ctest -N`), against CLAUDE.md's 400. The 117 editor tests pass.

## 2. Options and trade-offs

**2.1 NPC identity: id copies vs per-instance NPCs vs id copies plus "new person like this".**

- **Id copies (today):** this is right for "the TA in four rooms", and it keeps triggers (`"npc": 101`), `NPC_TA1` and saves intact. Saves hold flags, not NPC state, so per-NPC state isn't an issue (R, SaveSystem per CLAUDE.md §3). It is wrong when an author copies a crowd member and then edits "this one's" lines, because that edits all nine Grunts.
- **Per-instance ids** (one entry per placed cell): this would split 132's nine copies into nine entries, burn ids in the shared props/NPC/item space (`DataConsistencyTest`), force story references to pick an instance, and need a template mechanism (`like`) in `Map::LoadNPCsFromJSON`, `MapCatalog`, `CheckNpcs` and the schema. That is a runtime change for a problem the editor can solve.
- **Recommended: keep id = person and make the choice explicit in the editor.** Placing an id that is already placed asks: "**Another place for the same person**" (today's behaviour, with `NpcNote`) or "**A new person like this one**" (duplicate the entry under a new id and name, then place it). The inspector header always says "Stands in 9 places: level 46,7 ..." (`PlacesOf`). Nothing changes at runtime, in saves or in C's references.

**2.2 JSON writes: text-preserving vs reformatting vs hybrid.**

- **Whole-file reformat** (parse, edit, `dump(2)`): this is a no-op diff for npcs, triggers and dialogues (fact 10), but it rewrites props.json, tiles.json, zones.json and all the sample files (git noise and merge conflicts with VS Code edits), and the noise can't be undone by "keep the bytes".
- **Pure text splicing** (AssetRegistry's `FindList`): exact, but today it only knows the entries of one top-level list.
- **Recommended hybrid** (generalising `AssetRegistry::Write`): change only the bytes of the edited entry or field. Format the new bytes in the entry's own style: `dump(indent)` re-indented to the entry's depth for multi-line files, one line for files whose entries are one line (zones, tiles). Re-parse the result and require it to equal the old value with exactly that change applied; otherwise refuse ("couldn't be changed safely; nothing was written", as at :186-188). This keeps the `$schema` and `_comment` lines and the CRLF/LF choice of each file.

**2.3 Shell: one docked studio window vs separate tool windows.**

- **Separate processes** (a map editor, a story editor), talking through files like `viewer.request`: each process has its own undo. An edit to `npcs.json` in one would show up as "changed outside" in the other and end its undo steps (MapViewerModel.cpp:288-309), so the tools would fight each other.
- **Recommended: one process, one window, ImGui docking** (already compiled in: Context.cpp:91). One shared `EditJournal`, and C's panels hosted as dock windows. `--map-view MAP` stays the entry point and keeps its viewer behaviour, and the layout goes to `mapview/studio.ini` (never the repo root). The cost: the window grows, and play-script screenshots of the editor need fixed panel sizes in `--screenshot` mode.

**2.4 Interactive props: as NPC entries vs through `PropExamined`.**

| | NPC entry (CaseFile, TreeObstical) | Prop + `PropExamined` trigger |
|---|---|---|
| Where the truth lives | one entry (npcs.json) | props.json + triggers.json (C's file) |
| Conditions | `visibleIf`, `looks`, dialogue `if`, `then` all work | in the trigger's `if` only |
| Art | `npcs/<Name>_Down.png`, one cell, no footprint walls; 3 load warnings per instance | any prop size, footprint, walls, Wall green |
| Robust to moving | the id moves with the cell | x,y triggers break silently (fact above), `"prop": ID` is safer but means every copy on the map |

**Recommended:** one editor action, "**Something to examine**", that picks the route from the picture. A picture in `npcs/` gives an NPC entry (prefilled with `visualOffsetY -16`, `zIndex 0.9` and still movement, as CONTENT.md says). A prop picture gives a `PropExamined` trigger by `prop` id, using C's trigger API (section 8). Also: Move and Delete warn when a trigger names the cell by x,y. B can do that now (B7) by reading `triggers.json`, the same way `NamesOfCells` does.

**2.5 Saving: every action saved at once (the owner's decision) vs an explicit Save.**

An explicit Save needs dirty state in memory across CSVs and JSON files, and loses work on a crash. It also conflicts with the VS Code workflow, where saved files are the truth. **Recommended:** keep saving at once for both kinds of author, and add a **History** panel (the journal's step names, "Undo to here", "Open backups folder") as the safety net non-programmers expect from a Save button.

**2.6 Play from here: a launched game process vs play inside the editor.**

Playing inside the editor needs `App` in the viewer's loop and hot reload, which is deferred (DETECTIVE_PLAN:64-66). A launched process reads the data fresh, so **hot reload stays deferred**, and it needs one new play-script command. Recommended: the launched process.

## 3. Recommended design

### 3.1 Flows

```
New person:   palette "People" tab -> [+ New person...] -> form: Name*, Picture (strip of the 4
              directions, warnings for missing ones), Facing, "Moves: still / wanders r / patrols"
              -> [Create and hold] (npcs.json entry; id hidden) -> click cell (CSV)
              = ONE undo step over 2 files.
Quest flag:   select person -> Inspector:
                Appears when [ C's rule picker ]   (visibleIf)
                Looks        [+ look: when ... picture ...]
                Says         [entry 1: when [picker] / lines textbox] [+ entry] | or "conversation:
                             night_student [Open in story editor]" (C)
                After talking[ C's effect picker: set flag (C's flag list / new flag) ]
                Sight        range / direction; "flag when it walks up" shown only if range > 0
              every field: errors in red under it (CheckNpcs at field), saved at once.
See it:       toolbar "Story state: [start | C's situations | custom flags]" -> map redrawn with
              visibleIf/looks evaluated (hidden NPCs drawn as ghosts).
Play here:    right-click cell -> "Play from here (with this story state)" -> game window opens there.
```

### 3.2 Classes: pure logic separate from ImGui, as in `MapEditor` / `MapViewerModel` / `MapEditPanel`

| Class (files) | Pure? | Role |
|---|---|---|
| `JsonEdit` (engine/include/JsonEdit.hpp, src) | pure | text-preserving entry and field splice, style detection, locate |
| `TextDocument`, `EditJournal` (EditJournal.hpp) | pure apart from files (SafeFile) | multi-file steps, backups, outside changes |
| `NpcEditor` (NpcEditor.hpp) | pure | `npcs.json` entry ↔ form fields, `JsonEdit::Change`s, field-anchored problems, free id, new person |
| `ZoneEditor` (ZoneEditor.hpp) | pure | draw, move, resize, rename zones → `JsonEdit::Change`s; checks through `MapChecks::ZoneErrors` |
| `PlayFromHere` (PlayFromHere.hpp) | pure | script text and its problems |
| `ProcessLauncher` (ProcessLauncher.hpp) | OS | `SelfPath()`, `Launch(exe, args)` |
| `FallbackImages` (FallbackImages.hpp) | pure `ImageSource` adapter | reads images missing under the root from a fallback root, read-only (the sample game) |
| `NpcInspector`, `ZonePanel`, `HistoryPanel`, `EditorShell` (engine/src) | ImGui only | drawing and input |

`MapViewerModel` gains `SetRules(const Rules*)` and a `StoryState` (a set of flags and items) used by `MapPreview::Build` through an optional callback, `std::function<NpcShown(const CatalogEntry&)>` (hidden yes/no, texture override). `MapPreview` stays free of Rules. With the default callback the output is unchanged, so `check_map all` (`MapParity`) is unaffected.

### 3.3 The JSON document layer (B owns it; C reuses it)

```cpp
namespace JsonEdit {                         // pure, headless
struct Change {
    enum Kind { SET, INSERT, REMOVE } kind;
    std::string list;                        // top-level array: "npcs", "zones", "triggers", "dialogues"...
    nlohmann::json key;                      // the entry's "id" (int or string): never an index
    std::string field;                       // "" = whole entry; else top-level field ("name", "dialogue")
    nlohmann::ordered_json value;            // SET / INSERT
    nlohmann::json after;                    // INSERT: id of the entry to insert after (null = end)
};
// Only the bytes of changed entries/fields differ; false + error unless parse(out) ==
// old with exactly these changes (re-parse-and-compare, as AssetRegistry::Write :186).
bool Apply(const std::string& text, const std::vector<Change>& changes, std::string& out, std::string& error);
struct Location { int line, col; };          // for Diagnostics and "Open in VS Code"
std::optional<Location> Locate(const std::string& text, const std::string& list,
                               const nlohmann::json& key, const std::string& field = "");
}
class EditJournal {                          // one per editor process; every panel shares it
public:
    explicit EditJournal(std::string backupDir);          // mapview/backup
    struct Write { std::string path, after; };            // whole new text per file
    struct External { std::function<SafeFile::Result(bool undo, std::string&)> step; std::string path; };
    // Checks every file still holds what was read (BothAsRead, generalised); backs each up before its
    // first change; writes in order; if one fails, the written ones go back. One user action = one step.
    SafeFile::Result Do(const std::vector<Write>& writes, const std::string& what, std::string& status);
    SafeFile::Result Undo(std::string& status);
    SafeFile::Result Redo(std::string& status);
    bool CanUndo() const; bool CanRedo() const;
    std::vector<std::string> History() const;
    const std::string& Text(const std::string& path);     // the file as last read or written
    // Files changed outside since: their steps, and every step that touched them, end (spec rule 5).
    std::vector<std::string> Sync();
};
```

Steps store the whole text before and after. That is exact and simple, and small (npcs.json is 1423 lines, about 40 KB). `MapDocument` keeps its field-level CSV splice and its tested undo. `MapViewerModel::Edits::order` gains a third kind of turn, "journal step", so that undo goes back through CSV steps and JSON steps in the order they were made. Moving the CSV layers into the journal is a later, optional step. C needs: `Apply` with `list` + `key` addressing for `triggers`, `dialogues` and its story file; `Locate` for "jump to"; `History()`; and the guarantee that a step can span files (for example, a trigger plus an NPC's `then`).

### 3.4 Rules in the editor

`MapViewer::Run` loads `ItemDatabase::Load(ResourcePath("/data/items.json"))` and then builds `ContentTools::GameRuleSet`, as `--schema` does (main.cpp:114-115). The editor runs inside each game's exe (RPGEngine, LostProperty, RPGEngineSample), so each one gets its own game's kinds and nothing is hard-coded. `GameRuleSet` is rebuilt when `Poll` sees items.json, dialogues.json or the game's own files change. To evaluate a story state it needs one accessor added: `GameContext& Scratch()` (its `m_Game` is private: ContentTools.hpp:45). Tests inject `Rules` built with `RegisterEngineRules` into `MapViewerModel::SetRules`, so the fixture roots keep working. Live checks: `CheckNpcs(json, rules)` (NpcRules.hpp:44) on the edited entry, with each message's `where` (`npcs.json: NPC 147: dialogue[0]...`) mapped to its field.

## 4. Phased steps

Each step is one branch (`editor/<topic>` or the lead's phase name) and one PR. Each adds tests in `engine/files.cmake` `TEST_FILES`, a CLAUDE.md update and a play-test, and assumes `editor/move-and-npcs` has merged. Sizes assume one developer.

- **Test counts:** the expected ctest totals below follow the B-number order, starting from 409 today (V, `ctest -N`). Each step adds exactly the tests it lists, so with another order the deltas are the same.
- **New test files** (each goes in `TEST_FILES`, engine/files.cmake:130):
  - JsonEditTest.cpp, EditJournalTest.cpp, NpcEditorTest.cpp, PlayFromHereTest.cpp, ZoneEditorTest.cpp, ShortcutsTest.cpp, SpriteImportTest.cpp, FriendlyErrorsTest.cpp, EditorShellTest.cpp, FallbackImagesTest.cpp.
  - Existing suites gain cases: `PlayScriptTest` and `PlaytestTest` both live in tests/PlaytestTest.cpp (V: `TEST(PlayScriptTest, ...)` at :16); `CommandLineTest` is in tests/CommandLineTest.cpp.
- **New `--map-view` options:** each goes into the `--map-view` row of the `ParseCommandLine` table (main.cpp:72-76), is read next to `--prop`/`--tile` (main.cpp:80-93), and gets a `CommandLineTest` case:

  | Option | Added in | `CommandLineTest` case |
  |---|---|---|
  | `--state FLAG[,FLAG...]` | B4 | `StateIsAListOfFlags` |
  | `--bench N` | B6 | `BenchIsACount` |
  | `--tool NAME` | B7 | `ToolIsAKnownTool` |
  | `--select X,Y:X,Y` | B8 | `SelectIsTwoCells` |
  | `--edit-copy` | B1 | `EditCopyIsAFlag` |

**B1. Editor safety for all three games (S, 3 days; mergeable alone).**

- *Changes:*
  - `ViewerProcessAlive(pid, ownName)` accepts the running exe's own file name, so all three games hold the lock (MapViewerModel.cpp:718-738).
  - The LostProperty and sample copy steps (games/lost_property/CMakeLists.txt:14-17, games/sample/CMakeLists.txt:10-20) write a marker, `Resources/.copied-by-build`. Installed folders from `cmake --install` don't get one. `WhyNotEditable()` refuses a root that has the marker: "this is the build folder's copy; the next build overwrites it; set RPGENGINE_RESOURCE_DIR". `--edit-copy` overrides that, for experiments.
  - `FallbackImages` (engine/include/FallbackImages.hpp, an `ImageSource`): an image missing under the root is read from a fallback root, taken from an optional `Resources/assets-from.txt` (the sample's says `../../../Resources`, mirroring its CMake list). The editor only reads through it and never writes through it. So `RPGENGINE_RESOURCE_DIR=games/sample/Resources RPGEngineSample --map-view <map> --edit` draws the sample's source maps and edits only its own CSV and JSON files.
  - Fix the stale lines of the 2026-12-19 spec and CLAUDE.md:235.
- *Tests:*
  - `MapViewerModelTest.AViewerOfAnyOfOurGamesHoldsTheLock`, `MapViewerModelTest.ABuildCopyIsNotEditable` (a fixture root with the marker).
  - `FallbackImagesTest.MissingImagesComeFromTheFallback`, `FallbackImagesTest.NoFallbackFileMeansMissing` (FakeImages from tests/MapFixture.hpp).
  - `CommandLineTest.EditCopyIsAFlag`.
- *Check:*
  - `LostProperty --map-view Platform --edit --screenshot mapview/b1.png`, without the variable: the PNG shows the red "build folder's copy" line in place of the tool row.
  - `RPGEngineSample --map-view <map> --screenshot mapview/b1s.png`, with the variable pointing at the sample's source: the PNG has no pink missing-texture squares, and the Problems line says "0 error(s)".
- *Verify:* `ctest` 409 → 414 pass.

**B2. JSON document layer and journal (M, 4-5 days).**

- *Changes:* `JsonEdit`, `TextDocument`, `EditJournal`. `MapViewerModel::Save` (props/tiles) and `WriteWarps` move onto the journal, so **new props and warps become undoable**. This lifts the limit in spec line 74; record it.
- *Tests:* `JsonEditTest.OnlyTheChangedEntryChanges`, `.KeepsCrlfSchemaAndComments`, `.OneLineFilesStayOneLine` (zones.json), `.RefusesAListWithANonEntry`, `.EveryRealDataFileRoundTrips` (all three games: a SET to the same value gives identical bytes), `.AddressedByIdNotIndex`. `EditJournalTest.AStepOverTwoFilesIsAllOrNothing`, `.AnOutsideChangeEndsOnlyStepsThatTouchedIt`, `.BackupBeforeFirstChange`, `.NoBackupNoWrite`. `MapViewerModelTest.UndoTakesBackAWarp`, `.UndoTakesBackANewProp`. The existing `AssetRegistryTest` cases all still pass.
- *Verify:*
  - Copy `Resources/` to a scratch folder, edit one prop with the form, then run `git diff --no-index --stat Resources/data/props.json <copy>/data/props.json`. Expected: 1 file changed, only the lines of that one entry. A byte compare (`cmp`) of every other file in `data/` shows them identical. Then undo and run `cmp` again: identical to the original.
  - `ctest` 414 → 426.

**B3. NPC names, the "New person" form and a read-only inspector (M, 4-5 days).**

- *Changes:*
  - An optional `"name"` field in npcs.json: the schema (ContentTools.cpp:263-288), then `--schema Resources/schemas` (only the detective game has schemas). `MapCatalog` label = name when present; `--map-text` legend; `ContentTools::NpcLabel` (:94-95), which C's story report reuses.
  - `NpcEditor::FreeId(catalog)`: 100-199, then 1000-1999, a constant next to `AssetRegistry::FIRST_ID`.
  - `NpcEditor::NewPerson(form) -> std::vector<JsonEdit::Change>` and placing it in one journal step.
  - The "Same person / New person like this" choice.
  - A read-only `NpcInspector` that shows every field, `PlacesOf`, and warnings: `flagOnInteract` without sight (13 today), unknown fields (NPC 114's `flags`), missing walk directions.
- *Tests:* `NpcEditorTest.NewPersonGetsAFreeIdOutsideOtherKinds`, `.NewPersonIsPlacedInOneStep`, `.LikeThisCopiesEverythingButIdAndName`, `.WarnsAboutAFlagOnInteractWithoutSight`, `.WarnsAboutUnknownFields`. `MapCatalogTest.ANameIsTheLabel`. `ContentToolsTest` (schemas up to date). `DataConsistencyTest` unchanged.
- *Check:* `--map-view ExamOffice --edit --at 11,2 --screenshot mapview/b3.png`. The right panel must show "Attendance sheets..." with "Stands in 3 places" and the 3 cells, no id-only header, and the warning "missing walk directions: Up, Left, Right".
- *Verify:*
  - `--check` reports 0 problems.
  - Add a name to a copy of `npcs.json` and run `--map-text` on it: the legend uses the name.
  - `ctest` 426 → 432.

**B4. Rules in the editor: editing in the inspector, story-state preview (M-L, 5-6 days; needs C's picker for full use).**

- *Changes:* `GameRuleSet` in the viewer and `Scratch()`. Editable fields:
  - name, picture, facing, movement;
  - patrol cells, picked on the map;
  - sight;
  - inline dialogue entries (lines; `if` through C's condition/effect widget);
  - `visibleIf`, `looks` and `then` through C's widget. Until that lands, a JSON textbox with live `CheckNpcs`.
  - "Open in VS Code at line" through `JsonEdit::Locate`.
  
  Plus the story-state dropdown and the `NpcShown` callback.
- *Tests:* `NpcEditorTest.ProblemsAreAnchoredToTheirField`, `.EditingLinesKeepsTheRestOfTheEntry`, `.ATreeDialogueIsLinkedNotEdited`. `MapViewerModelTest.AHiddenNpcIsAGhostInThatStoryState`, `.ALookChangesTheSprite`, `.DefaultStateDrawsAsBefore`. `CommandLineTest.StateIsAListOfFlags`.
- *Check:* the play script `map_parity.play` still passes.
- *Verify:*
  - `--map-view NTUT --screenshot a.png` and `--map-view NTUT --state took_case_file --screenshot b.png`. NPCs whose `visibleIf` holds only with that flag are full sprites in b.png and ghosts in a.png. Every other pixel is the same, checked by the same pixel compare as `DirtyRedrawEqualsFullRedraw`.
  - `ctest` 432 → 439.

**B5. Play from here (S-M, 3 days).**

- *Changes:* a play-script command `play` (`PlayCommand::Kind::PLAY`): the script ends and the game goes on. In `main.cpp`, on `Playtest::HandedOver()`: `GameInput::SetSource(nullptr)`, swap interval 1, `context->Update()` pacing, the saved volume, and the report written. Saves stay in `<out>/user` (main.cpp:145-158), so the player's own saves are never touched.
- *Generated script:* `PlayFromHere::Script(PlayStart{map, x, y, flags, items, effects})` makes `wait_until state TITLE` / `press Z` / `wait_until state OVERWORLD` / `flag ...` / `warp MAP X Y` / `play`. `Problem(start, scene)` refuses a cell that isn't walkable. `ProcessLauncher::Launch(SelfPath(), {"--script", "mapview/play/<map>_<x>_<y>.play", "--out", "mapview/play/run"})`.
- *Measured:* the same script without `play` (`analysis\B\play\from_here.play`) PASSED in 7 frames and 1.0 s wall (V). The editor needs no hot reload.
- *Tests:*
  - In tests/PlaytestTest.cpp: `PlayScriptTest.PlayIsTheLastCommand` and `PlaytestTest.PlayHandsTheKeyboardBack`.
  - In the new PlayFromHereTest.cpp: `PlayFromHereTest.ScriptParsesWithTheGamesParser`, `.RefusesAWall`, `.FlagsComeBeforeTheWarp`, `.CheckedInScriptIsWhatTheEditorWrites`. The last compares with `tests/play/from_here.play`, which runs in Linux CI with `expect map`/`expect flags.X` in place of `play`.
- *Verify:*
  - `RPGEngine --script tests/play/from_here.play --hidden --out <scratch>` PASSED in under 10 frames (my prototype: 7).
  - `ctest` 439 → 445.
- *Needs a person:* the hand-over has to be felt and played.

**B6. Latency (M, 3-4 days; sets A's requirement).**

- *Changes:*
  - A fast path when only the map's own CSV changed and the model made the change: skip the second parse of the 4 data files, `MapCatalog::Load`, `ColorGrade::Load` and `ReadWarps` (about 15-20 ms on NTUT).
  - Render only the dirty rectangle (changed cells plus their footprints, from `MapEditor::FootprintIn`) and upload it with `glTexSubImage2D` (Render: 50 ms → a few).
  - Profile `MapPreview::Build` (51 ms) with the scratch harness, and cache per-id covered cells and diagnostics if they dominate.
  - Add `--map-view MAP --edit --bench N`, which prints the median and p95 for `Do` and `Undo` (the harness, moved into the engine).
- *Tests:* `MapViewerModelTest.DirtyRedrawEqualsFullRedraw` (pixel-identical `Rgba` after random edits on a fixture), `.FastPathRereadsDataWhenItChanged`, `CommandLineTest.BenchIsACount`.
- *Verify:*
  - `--bench 20` on NTUT in Debug: p95 ≤ 100 ms (now median 138-184, max 205-227); report level and a generated 200x200 map.
  - `ctest` 445 → 448.
- *Requirement for A:* if after B6 NTUT Debug p95 is still above 100 ms, or the 200x200 map is above 250 ms, A provides the GPU canvas. It must reuse `MapCatalog`/`MapLayout`/`DepthOrder` and keep `check_map all` passing; B keeps the CPU `Render` for `--map-image` and tests.

**B7. Zones tool and cell-reference safety (S-M, 3 days).**

- *Changes:* `Tool::ZONE`: drag to make a zone, drag edges to resize, rename, delete. It writes `zones.json` through `JsonEdit` (one-line style kept), with `ZoneErrors` live. Move and Delete warn when `triggers.json` names the cell by x,y, or a zone covers it.
- *Tests:* `ZoneEditorTest.DrawingWritesOneLine`, `.ResizeKeepsId`, `.RenamingWarnsAboutTriggersUsingIt` (it reads trigger names; C edits them), `.ZoneOutsideMapRefused`. `MapEditorTest.MovingAPropATriggerNamesWarns`. `CommandLineTest.ToolIsAKnownTool`.
- *Check:*
  - `--map-view Class12F --edit --tool zone --at 1,3 --screenshot mapview/b7.png`. `back_of_the_class` must show as selected, with resize handles on its 3x3 rectangle at 0,2-2,4, and the panel must say "used by 1 trigger: ink_on_the_floor".
  - `zones.play` still passes.
- *Verify:* `ctest` 448 → 454.

**B8. Palette and selection UX (M-L, 6-7 days).**

- *Changes:*
  - Category tabs (People / Props / Items / Tiles), labelled by name with the id dimmed and hidden in simple mode, and drag and drop from the palette.
  - Rectangle select, multi-move and Delete as one `MapEdit`: `MapEditor::MoveMany(scene, catalog, cells, by, withWalls)`.
  - Copy/paste stamps: `MapEditor::Stamp`, a rectangle of props-layer ids plus own walls, refused per cell by the `Place` rules.
  - Shortcuts: G/S/P/W/Z for the tools, Ctrl+C/V, arrows to nudge, F to frame the selection.
  - Problems drawn on the map as red or yellow cell marks from the existing `Diagnostic` x,y.
  - A first-run guide: a 4-card overlay, dismissed once, remembered in `mapview/studio.ini`.
- *Tests:* `MapEditorTest.MoveManyIsOneStep`, `.StampRefusesOccupiedCells`, `.StampCarriesOwnWalls`. `ShortcutsTest.EveryToolHasOneKey` (the pure key table, kept out of `MapEditPanel`). `CommandLineTest.SelectIsTwoCells`.
- *Check:* `--map-view Class12F --edit --select 3,3:8,6 --screenshot mapview/b8.png`. The PNG must show an orange rectangle around cells 3,3-8,6, every prop whose id is inside it outlined, and the panel "N things selected" with N equal to the props-layer cells holding an id in that rectangle (count with `--map-text Class12F`). The palette must show the four tabs, with names instead of `PROP_*` ids in simple mode.
- *Verify:*
  - In a copy of Resources: select, Ctrl+C, Ctrl+V into an empty area, then Undo. `cmp` of the props CSV with the original is identical.
  - `ctest` 454 → 459.

**B9. Non-programmer pack (M, 4-5 days; needed only if the owner says others will author).**

- *Changes:*
  - A sprite import wizard. It copies chosen PNGs to `npcs/<Name>_<Dir>[2|3].png` with exact case. It refuses names that differ only in case from an existing file, because Windows would overwrite and Linux would miss (`AssetNamesTest`). It checks that all 4 directions are present or explains the fallback (NPC.cpp:303-330) and checks the size against the common 16x24 (V: 104 of 128 sprites).
  - Plain-language messages for each `CheckNpcs` and `ZoneErrors` pattern.
  - A "simple mode" switch that hides ids, file paths (MapEditPanel.cpp:50 prints the CSV path), raw JSON boxes and the "999" wording.
  - The History panel.
- *Tests:* `SpriteImportTest.CaseOnlyClashRefused`, `.MissingDirectionsExplained`, `.NamesAreExactCase`, `FriendlyErrorsTest.EveryCheckNpcsMessageHasAPlainVersion`.
- *Verify:*
  - Import 4 PNGs named `janitor down.png` and so on into a copy. Expected: `npcs/Janitor_Down.png` ... `Janitor_Right.png`, and `AssetNamesTest` passes on the copy.
  - `ctest` 459 → 463.

**B10. Studio shell and panel host (M, 4 days).**

- *Changes:* `EditorShell` with a dock space, the map canvas, the palette, the inspector, problems, history, and a panel host for C:

  ```cpp
  struct EditorPanel { virtual const char* Title() const = 0; virtual void Draw(EditorContext&) = 0; virtual ~EditorPanel() = default; };
  void EditorShell::Add(std::unique_ptr<EditorPanel>);
  ```

  `EditorContext` gives the journal, `GameRuleSet`, `MapViewerModel`, `Reveal(ref)` and `PlayFromHere`. The layout goes to `mapview/studio.ini`.
- *Tests:* `EditorShellTest.RevealAnNpcGivesItsCells` ("npc:137" → the cells from `PlacesOf`), `.RevealAZoneGivesItsRectangle`, `.RevealAMapCell` ("map:NTUT@12,54"), `.UnknownRefsAreRefused`.
- *Check:* `--map-view NTUT --edit --screenshot mapview/b10.png` uses the default layout (no `studio.ini` is read in screenshot mode). The PNG must show docked tabs titled Map, Palette, Inspector, Problems and History, plus one C panel registered through `Add`. The map is centred as today.
- *Verify:*
  - After a normal run, `mapview/studio.ini` exists, and no `imgui.ini` appears in the working directory or the repo root.
  - `ctest` 463 → 467 (459 → 463 if B9 is dropped).

Order for the owner: B1 → B2 → B5 → B3 → B4 → B6 → B7 → B8 → B10 (B9 dropped). Order for non-programmers: B1 → B2 → B3 → B4 → B6 → B9 → B8 → B5 → B7 → B10. That is about 41 days for everything, about 32 without B9.

## 5. Risks and mitigations

- **Data loss in a step over several files:** pre-check every file, write in order, roll back the ones already written (the `DoBigger` pattern, MapViewerModel.cpp:375-394). Covered by the test `AStepOverTwoFilesIsAllOrNothing` and by a backup before each file's first change.
- **Outside edits in VS Code:** a VS Code buffer with unsaved edits can later overwrite the editor's write. The editor can't see unsaved buffers. Mitigations: the `Poll` status line, the spec's "before merging, use it with unsaved text in VS Code" trial repeated for npcs.json, and a CONTENT.md note to close the file or reload it.
- **Id space** (V, detective game): props use 46 ids below 100 (3-89), plus 200-899 and 990/999. NPCs use 100-146, items 254-255. Free: 56 ids in 100-199 (108, 131, 135 and 147-199) and everything from 1000 up. Editor-made NPC ids take 100-199 first, then 1000-1999, so they never collide; `DataConsistencyTest` and `NpcEditorTest.NewPersonGetsAFreeIdOutsideOtherKinds` guard this. Each game has its own Resources and id space (V: LostProperty NPCs 101-111, props 300-316, items 401-405).
- **Three games' Resources:**
  - LostProperty and RPGEngineSample both edit a build copy unless `RPGENGINE_RESOURCE_DIR` is set. B1's marker refuses that copy for both.
  - The sample's source folder has no images. B1's image fallback (`FallbackImages`) draws it from the main Resources, and writes still go only to the sample's own CSV and JSON files.
  - The lock (B1).
  - Rules come from each exe's own `MakeGame` through `GameRuleSet`.
- **Linux case sensitivity:** the import wizard and `AssetNamesTest`. Never create a file by changing only its case on Windows (CLAUDE.md §1 `git mv -f`).
- **Determinism and CI:** the `play` command is used only by generated scripts, never in `tests/play/` (CI would hang waiting for a keyboard). `PlaytestTest` covers it headlessly.
- **Parity:** the `NpcShown` callback defaults to today's behaviour, and `map_parity.play` is rerun in B4 and B6.
- **Performance creep:** each overlay adds to the rebuild; `--bench` is run in every PR that touches the canvas.
- **Overturned owner decisions:** see section 6.

## 6. Fit with CLAUDE.md and the 2026-12-19 spec

- **Engine and game:** all new classes are in `engine/`, name no detective concept, get rule kinds only from `GameRuleSet`, and get topics through C's metadata. "Name", "person" and "zone" are generic.
- **Data first:** the editor writes the existing files. No new runtime data except the optional `"name"`, which is additive. The save format doesn't change, so no `SAVE_VERSION` bump: NPC state isn't saved and `name` is never read by game rules.
- **Safe writes:** CSVs only through `MapDocument` and `SafeFile::Replace`. JSON through `JsonEdit` and `EditJournal`, with a backup before the first change and a refusal if the file changed outside (spec Files 1-6).
- **Schema:** adding `name` = schema generator plus `RPGEngine --schema Resources/schemas` in the same commit (ContentToolsTest:79-87 fails otherwise).
- **Files:** new files go in `engine/files.cmake`. `PTSD/` is not touched. There are no new dependencies (ImGui docking is already built), so no CI downloads.
- **Owner decisions to confirm:**
  - (a) creating NPC entries from the editor (overturns spec line 24);
  - (b) warps and new props in undo (spec line 74 said not);
  - (c) the `"name"` field;
  - (d) launching the game from the editor (play from here) instead of hot reload, which stays deferred (DETECTIVE_PLAN:64-66);
  - (e) keeping "every action saved at once" for non-programmers too.
- **Docs to change:**
  - CLAUDE.md §3 "Map editor": the new classes and the B1 notes, and fix the stale note at line 235;
  - CLAUDE.md §4 table: "An NPC: the editor's New person...";
  - README roadmap;
  - DETECTIVE_PLAN: a phase row per step and the decisions above;
  - CONTENT.md: NPC recipes through the editor, "Something to examine", zones, play from here. Its "A new room, step by step" steps 4-5 still say to type ids and warps by hand;
  - a new spec `docs/superpowers/specs/2026-12-2x-npc-authoring-design.md`.

## 7. The two kinds of authors

| | The owner (JSON, VS Code, git, CLI) | Non-programmers (never open JSON) |
|---|---|---|
| Source of truth | the JSON files; the editor is a fast front end; "Open in VS Code at line" is everywhere | the editor; files are an implementation detail |
| Ids | shown, dimmed | hidden; names required (B3 makes `name` mandatory in simple mode) |
| Conditions and effects | C's picker plus a raw JSON box with live checks | C's picker only, with flags from C's registry; no raw box |
| Errors | `npcs.json: NPC 147: then[0]: give_item: unknown item "Lamb"` | "Janitor gives an item that doesn't exist: Lamb. Pick one from the list." |
| Pictures | copied by hand; `--check` | import wizard (B9) |
| Launch | `--map-view MAP --edit` and the VS Code task | a double-click "Studio" shortcut in the `cmake --install` folder (the editor is in the same exe); B1's marker separates a build copy from an installed folder |
| Dropped or delayed | B9 dropped; B8 guide and simple mode skipped; B5 early | B5 later, after authoring works; B9 required |
| Hidden | nothing | Walls "999", file paths in the status line, ids, Copy "Map x y" |

The design works under either answer: B1-B8 and B10 serve both, and only B9 and the defaults change.

**Questions for the owner:**

1. Will anyone other than you author stories, and if so must they never see ids or JSON? That decides B9 and simple mode.
2. May the editor create `npcs.json` entries and add a `"name"` field, overturning spec line 24?

## 8. Interfaces with A and C

**B gives C:**
- `JsonEdit::Apply/Locate` and `EditJournal` (section 3.3).
- `EditorShell::Add(EditorPanel)` and `EditorContext`.
- `PlayFromHere::Launch(PlayStart)`. C calls it with a situation's flags and items.
- `MapViewer::Reveal(ref)`, map-side navigation for C's link format (`npc:ID` → cells from `PlacesOf`; `zone:ID`; `map:NAME@X,Y`).
- Zone geometry (ids, map, rectangle) for C's `ZoneEntered` triggers.
- The NPC `name` for labels.

**B needs from C:**
- **C's condition/effect widget.** C owns its model, signature and metadata; B only embeds it. What B needs from it:
  - it can be drawn inside an inspector field (an ImGui child region of the NPC inspector), once per field (`visibleIf`, each `looks[i].if`, each `dialogue[i].if`, `then`);
  - it reports whether this frame changed the value (a bool "changed" result), so the inspector writes one journal step per change;
  - it reads and writes the field's JSON, so B can turn it into a `JsonEdit::Change` and check it with `CheckNpcs`;
  - it gets the game's `Rules` and name lists (flags, items, dialogues, clues and other topics) from what B passes in: `GameRuleSet::Get()` and the editor's data. It never hard-codes kinds.
- The flag list from C's registry (names and descriptions), for the pickers and the story-state dropdown. The form is C's to choose.
- Situations as sets of flags and items, for "Story state" and play from here.
- The link format.
- "Open dialogue tree ID" in C's panel.
- For "Something to examine", a way to create a `PropExamined` trigger that produces `JsonEdit::Change`s for B's journal. The name and signature are C's.

**B needs from A:** the GPU canvas technique, only if B6 misses the budget in section 1.3 (A reuses `MapCatalog`/`MapLayout`/`DepthOrder`; `check_map all` stays green). A owns the in-game ImGui overlay; B doesn't add ImGui to the game loop. Play from here runs the normal game with no editor UI.

**Disagreements (separate note):**
- The brief lists the interactive props as CaseFile and TreeObstical. There are also invisible `NONE` NPCs (120-122, `"visible": false`), `Bed` (123), `Sign` (129) and CaseFile 145. The NPC-as-prop pattern is broader than listed.
- The story report counting `flagOnInteract` as a setter (C's fact) affects 13 NPCs today. B's inspector warning (B3) and C's corrected report should use the same rule (setter only when `sightRange > 0`).

**Artefacts** (they were in the planning session's scratch folder, `analysis/B/`, and were not kept):
- `bench\bench.cpp` and `bench\bench.exe` (the latency harness); `bench\dumpcheck.cpp` (the formatting round-trip check);
- `bench_run2.txt` (raw numbers from run 2);
- `shots\*.png` (editor screenshots);
- `play\from_here.play` and `play\run\report.txt` (the play-from-here prototype);
- `img\*.png` (map images).
