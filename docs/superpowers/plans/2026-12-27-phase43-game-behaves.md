# Phase 43: the game behaves. Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development to implement this plan task-by-task.

**Goal:** The world stands still while a menu or a conversation is open, people see and walk only where they could, changing maps always
leaves the game in order, and a shop can always be used and closed.

**Architecture:** One place per rule: the pause is set each step from the state (never by open/close pairs), arriving on a map is one function,
sight is one pure function for the game, the preview and the story scripts, and a shop's list is a pure class that `ShopMenu` draws.

**Tech Stack:** C++17, PTSD (SDL2/OpenGL), nlohmann::json, googletest; play scripts for what needs a window.

**Spec:** `docs/DETECTIVE_PLAN.md`, "After phase 41", row 43, and the faults below (reproduced in the evaluation of 2026-12-25/26).

## The faults

| | Fault | Cause |
| --- | --- | --- |
| 1 | The world runs under menus and conversations | nothing calls `Map::SetPaused(true)` |
| 2 | A walk-up replaces an open conversation, whose `then` and `DialogueEnded` never run | the same |
| 3 | People see through walls; a walk-up that can't arrive freezes the player for good | `NPC::PlayerInSight` looks at coordinates only; `ChasePlayer` never gives up |
| 4 | A shop with nothing to show can't be closed; TAB does nothing until something is bought, then may show another shop's goods | `ShopMenu::Update` returns before it reads X; `App::OpenShop` never calls `SetBuyData`/`SetPlayerInventory` |
| 5 | Buying emits no `ItemObtained` | `App::ProcessShopState` calls `Character::AddItem` |
| 6 | The `warp` effect keeps the old map's music | `App::Warp` never calls `PlayBGM` |
| 7 | A `warp` during a walk-up leaves the player locked | `Map::ClearMap` doesn't end the walk-up |

## Global Constraints

- One commit per fault, each with a test that fails before: headless where the logic is pure, else a play script.
- **Pictures:** every dump of the 24 scripts in `tests/play/` stays the same (`--compare-dumps`, 0 pixels). A dump that has to change is named in the
  report with the reason. Known trap: `Prop::Update` and `Character::Update` also set the depth a thing is drawn at; skipped while paused, the chairs in
  ExamOffice come out under the desks. Depth is set every step, paused or not.
- Engine code names no game. New rules in pure classes without SDL or drawing. New files go in `engine/files.cmake`.
- C++17, `PascalCase` classes, `m_Name` members, 4-space indent; format only the lines you change. No new compiler warnings. `PTSD/` isn't touched.
- Plain English in comments and messages, as the code around them.
- Out of this phase: waiting or moving effects, a shop's stock being saved, long shop lists, new rule kinds, any new look.
- `CLAUDE.md`, `README.md`, `docs/CONTENT.md`: say in the report what they should say; they are joined at the end.

## Review Focus

- A menu opened in the middle of a walk-up: closing it, the walk-up goes on and its conversation comes once. (A)
- A person whose `visibleIf` stops holding while they walk up: the player is free again. (A)
- A flag set inside a conversation that shows or hides a person or changes a look: seen at once, not after the conversation. (A)
- Z pressed towards somebody else during a walk-up: nothing happens; one conversation at a time. (A)
- Selling the last thing in the bag, or buying the last one in stock: the list stays usable, the cursor on a row that exists. (B)

---

## Base (done before the tasks): `Sight`

`engine/include/Sight.hpp`: `std::vector<Sight::Cell> Sight::Cells(int x, int y, const std::string& direction, int range, const Open& open)`, the cells
somebody at x,y looks over, nearest first, up to the first that isn't open. `tests/SightTest.cpp`.

### Task A: the running world (faults 1, 2, 3, 6, 7)

**Files:** Modify `engine/src/App.cpp`, `engine/include/App.hpp`, `engine/src/AppDialogue.cpp`, `engine/src/AppPlaytest.cpp`, `engine/src/Map.cpp`,
`engine/include/Map.hpp`, `engine/src/NPC.cpp`, `engine/include/NPC.hpp`, `engine/src/Character.cpp`, `engine/include/Character.hpp`, `engine/src/Prop.cpp`,
`engine/include/Prop.hpp`, `.github/workflows/ci.yml`. Create `tests/play/behaviour/` (a small Resources folder with `assets-from.txt`, run with the sample's
program through `RPGENGINE_RESOURCE_DIR`; `.play` scripts beside it). Leave `ProcessShopState` and `OpenShop` to task B.

**Interfaces.** Consumes: `Sight::Cells`. Produces: `void App::ArriveAt(int x, int y)`, snapshot field `music`.

- [ ] A0. The test maps and the runner: `tests/play/behaviour/Resources` (maps `Clear`, `Blocked`, `Corner`...; built from the sample's data) and a loop in
  `ci.yml` beside the other scripts. Start from `scratchpad/architect/res2` and the `e*.play` files there, which reproduced these faults.
- [ ] A1 (1, 2). In `App::Step`, on the line before `m_Map->Update()`: `m_Map->SetPaused(m_CurrentState != State::UPDATE)`; the call in `EndDialogue` goes.
  `Map::Update` while paused: nobody moves, decides or sees, and no prop animates; but whether people are there, their look, their visibility and everybody's
  depth are set as always. So depth moves into `Prop::UpdateDepth()` and `Character::UpdateDepth()`, and the refresh of an NPC into `NPC::Refresh(const Map&)`.
  Water, lights and particles go on. Scripts: `menu_stops_world.play` (menu open 600 frames in sight of a walker: still `START_MENU`, `approaching` true, the
  walker's cell the same; closed: the conversation comes, once), `dialogue_kept.play` (a conversation started in sight of a walker: its `then` and
  `DialogueEnded` flags are set, then the walker comes), `look_in_dialogue.play` (a node's `set_flag` shows a person while the box is open: `render.npcs`).
- [ ] A2 (3). `NPC::PlayerInSight` uses `Sight::Cells` with `open` = `Map::IsWalkable`, the player's own cell counting as open. A walk-up that can't take a step for
  `NPC::BLOCKED_MS` (2,000 ms of game time) ends where it is: the person speaks from there, exactly as if they had arrived. A walker who is no longer there
  (`visibleIf`) ends the walk-up without a word. Z does nothing while the player is locked. Scripts: `blocked_sight.play`, `walkup_blocked_midway.play` (a zone at
  the seen cell shows a person in the way), `walker_vanishes.play`.
- [ ] A3 (7). `Map::ClearMap` ends a walk-up (the player unlocked, `approaching` false). Script: `warp_in_walkup.play`: after the warp, `hold Down` moves the player.
- [ ] A4 (6). `App::ArriveAt(int x, int y)`, called after any map is loaded: sets the player's cell, `Map::WarpTo`, stops them, clears the door flag, plays the map's
  music. Doors, the generated cave, `Warp` and both branches of `InitGameLoad` use it (a loaded save keeps its direction). `check_map` must not start music.
  Snapshot: `"music"`: the file's name, or null. Script: `warp_music.play`: a `warp` effect to a map with other music, and to one without.
- [ ] A5. All 24 scripts and the behaviour scripts pass; dumps compared.

### Task B: shops (faults 4, 5)

**Files:** Create `engine/include/ShopList.hpp`, `engine/src/ShopList.cpp`, `tests/ShopListTest.cpp`. Modify `engine/src/ShopMenu.cpp`, `engine/include/ShopMenu.hpp`,
`engine/src/App.cpp` (`OpenShop`, `ProcessShopState` only), `engine/src/ShopData.cpp`, `engine/include/ShopData.hpp`, `engine/src/StoryReach.cpp`, `engine/src/StorySearch.cpp`,
`engine/src/ContentTools.cpp`, `engine/files.cmake`, their tests. Create `tests/play/shop.play`.

**Interfaces.** Produces:
```cpp
class ShopList {   // what a shop's page lists and which row is picked; no drawing
public:
    enum class Mode { BUY, SELL };
    struct Row { std::string text, item, picture; };
    using Props = std::function<const ItemProperties&(const std::string&)>;
    void Open(std::vector<ShopItem> stock, std::map<std::string, int> bag, Props props);   // BUY, first row
    void Update(std::vector<ShopItem> stock, std::map<std::string, int> bag);              // after a sale: same page, the row kept if there is one
    void Toggle();
    void Move(int by);                                                                      // wraps; nothing without rows
    Mode GetMode() const;  const std::vector<Row>& Rows() const;  int Picked() const;       // -1 without rows
    std::string Empty() const;   // "Nothing for sale." / "You have nothing to sell."
};
```
- [ ] B1 (4). `ShopList` with tests: an unpriced or sold-out item isn't listed for buying (sold out: `quantity` 0); toggling works before anything was bought; another shop's
  goods never show; the row after a sale. `ShopMenu` draws it, shows `Empty()` when there are no rows, and X, Escape and TAB work on every page. Script `shop.play`
  (through `do {"shop": ...}`): buy, toggle, sell, an empty shop closed with X; dumps of each page.
- [ ] B2 (5). Buying goes through `GameContext::GiveItem` (one `ItemObtained` per thing), selling through `TakeItem`. The tools follow the game: a bought item fires
  `ItemObtained` triggers in `StoryReach`, so what phase 42 added to keep bought and obtained apart (`m_Obtained`, `m_ComesBack`) goes, and a trigger that waits for a sold
  item counts as a rule that asks for it (INCOMPLETE). The tests of phase 42 that said the opposite are turned round, each named in the report.
- [ ] B3. An item without a `buyPrice` in a `shop` can't be bought: `CanBeBought` leaves it out, and `--check` warns:
  `npcs.json: NPC 150: then[0]: shop: "Axe" has no buyPrice, so the shop doesn't offer it`.

### Task C: sight outside the game

**Files:** Modify `engine/src/MapPreview.cpp`, `engine/include/MapPreview.hpp`, `engine/src/MapRender.cpp`, `engine/src/StoryScript.cpp`, `engine/src/MapChecks.cpp`,
`engine/src/FriendlyErrors.cpp`, `tests/MapPreviewTest.cpp`, `tests/MapChecksTest.cpp`, `tests/StoryScriptTest.cpp`, `tests/FriendlyErrorsTest.cpp`.

**Interfaces.** Consumes: `Sight::Cells`, `MapCatalog::StaticSolid`. Produces: `Marker::SIGHT`'s text is `"<direction> <cells seen>"`.

- [ ] C1. The preview's sight strip ends before the first cell that never opens (a solid tile or prop, or a person who always stands there): NPC 133 in `maze` sees 2 cells, not 4.
  A move or an edit that changes a wall in the strip redraws it (`MapPreview::ChangedPart`), and the part comes out as the whole picture.
- [ ] C2. Story scripts pick a cell the person really sees, and keep other warps out of what they see: the same cells.
- [ ] C3. `--check` and the studio warn when a person with `sightRange` sees no cell at all: `NPC 133 "...": looks Left at a wall, so they never see the player`. No new warning in
  the three games. Simple mode says it in words.

## Order

A, B and C run side by side from the base; joined in the order C, B, A. Then: all tests, all scripts with their pictures, `--check` on the three games, the story scripts of every
situation, the documents, one review of the whole branch, and the owner's play-through of The Finals.
