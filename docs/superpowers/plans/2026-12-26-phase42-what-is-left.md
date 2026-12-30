# Phase 42: what is left (2026-12-27)

Branch `phase42/honest-tools`: built, reviewed as a whole, the review's wave of fixes made (dcfd603..e1ea7f2) and reviewed again: **ready to
merge**. Not pushed; that is the owner's call.

Checked at e1ea7f2: ctest 830 of 830; the 24 play scripts pass and their 78 pictures are the same as main's; the 13 story scripts pass; `--check`: The Finals
0 (9 warnings), the sample 0, Lost Property 3 (its search tries every order and stops). `--map-view NTUT --bench 20` gave a p95 of
68-103 ms while other builds ran; on the phase 43 branch, with nothing else running, 43-66 ms (limit 100 ms).

Left for a person: a play-test of the greyed-out *a conversation instead* and its hover text.

## First for the next content-check work

Found by the last review, not needed for the merge:

1. **A room the player can enter but not leave** is only a warning, or nothing. A problem when no usable warp and no `warp` effect leads out of a part of a map
   the player can be in.
2. **A goal behind a replaced warp is OK**: of two warps from one cell only the last works, but `WalkOf` and `StoryReach` still follow the first.
3. **A Resources folder with letters like é or 中 in its path** gives false problems on Windows: `MapGrid::LoadCsv` and probably `ItemDatabase::Load` open
   files without `fs::u8path`. Needed before phase 44, where people name their own folders. **Done in phase 44** (a manifest: `rpgengine_utf8`).
4. A start map that doesn't exist isn't reported. `RPGENGINE_RESOURCE_DIR` naming a missing folder falls back to the program's own without a word.
5. `--check` says OK to: a `warp` effect that lands outside its map or inside a tree; a trigger that waits for a map or NPC that doesn't exist; a misspelled field
   of an NPC (`"thn"`).

## Decisions made on the way (not yet confirmed by the owner)

- Ruling (task C): Lost Property's --check ends with 3, no longer 0 (its search tries every order and stops) — it isn't fully checked, and the last line says why. Cost if wrong: one constant.
- Ruling (task D): a PropExamined cell that can only be faced across a counter is a problem — the running game only talks across counters, it doesn't examine across them (App::HandleOverworldInteraction; tried in the base build by the agent). The brief said otherwise and was wrong. Cost if wrong: one condition in CheckReach.
- Ruling (task D): a person named by a trigger (NpcTalkedTo/DialogueEnded with "npc") counts as "does something" — the clue behind a walled-in person would otherwise still give OK. Cost if wrong: a warning becomes a problem for such people.
- Ruling (task A): the change to App.cpp, Map.cpp and SettingsMenu.cpp (file-scope constants that looked for Resources before main) is accepted though the brief didn't list them — they made `--check DIR` judge another folder and say OK, which is this phase's subject. Cost if wrong: part of one commit to take back.
- Ruling (task A): log lines of the studio and the story view go to stderr too — they are started from the same function and nothing reads them from stdout. Cost if wrong: one condition in main.
- Task A: b84ae58 (own temp folder per test) read and tested by the coordinator (13 lines, tests only; 26 tests x 8 at -j 6, no failure; failed before). Ruling: no separate re-review for it, the final review covers it — cost if wrong: a test helper to rename.
- Ruling (task D): the same rule holds for items lying in several places (another reachable copy makes the walled-off one a warning) — same reasoning as for people. Cost if wrong: one condition.
- Ruling (task B): null where a value is read is a wrong value and is named; a missing field stays fine — a null `if` silently opens a condition. Cost if wrong: a few hand-written nulls become problems.
- Ruling (task C): limit 14,000 moves though a loaded machine takes 13-34 s — the brief's 4x of The Finals (13,060) wins over "about 10 s". Cost if wrong: one constant.
- Ruling (task C): a lockout a cut could explain is said as uncertain, not hidden and not stated as fact. Cost if wrong: wording.
- Ruling (task C): a reachable shop selling an item some rule reads makes --check INCOMPLETE (exit 3), since the search never buys — the agreement says never OK when not everything was checked. Cost if wrong: such games get 3 instead of 0 until the search can buy.
- Ruling (task B): refuse Rename/Take-away while a broken entry names the thing, rather than edit broken entries — smallest honest behaviour. Cost if wrong: the author must mend the entry first.
- Ruling (task C): fix the tool, not the game: buying keeps emitting no ItemObtained in this phase, since tools must describe the game as it is. Cost if wrong: one line in the game and one in the tool later. For phase 43 (the game's faults): should buying emit ItemObtained?
