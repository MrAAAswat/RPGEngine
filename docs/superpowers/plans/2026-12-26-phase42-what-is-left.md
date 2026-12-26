# Phase 42: what is left (2026-12-27)

Branch `phase42/honest-tools`: all four tasks are joined and reviewed one by one, not pushed or merged. The final
review of the whole branch (at 6172819) says: **merge with fixes**, nothing critical. Work stopped here at the owner's wish.

Checked at 6172819: no compiler warnings; ctest 810 of 810; `--check`: The Finals 0 (9 warnings), the sample 0, Lost Property 3;
1,214 wrong values in the data files: no crash, no hang; `--map-view NTUT --bench 20` p95 36.7-39.3 ms. The 24 play scripts
and 78 pictures (all the same as main's) were run before the last commit of code, 94d4966.

## One wave of fixes, then one review of it

1. **`--check` can still run without end** (`StoryReach.cpp:128-144`, `Node`): it walks every path through a conversation. 10 topics
   that each offer all the others, or 22 two-way choices in a row, don't finish; the studio's Story panel would hang too (by
   reading). Visit each node once per pass of `Run`'s outer loop. Test 12 linked topics and 30 choices through the whole `--check`,
   since the search's own `Order::Tree` may do the same. Older than this phase.
2. **`--check DIR` with a folder that doesn't exist** checks the program's own folder and says OK (`main.cpp:195`): say so, exit 2.
3. **A goal behind a walled-off door is OK** (`MapChecks.cpp:358`, `Unreached`): a warp the player can't walk to is a problem if no
   other way leads to its map, else a warning. If it doesn't fit, CONTENT.md must say that it isn't noticed.
4. **A play script passes when a map's CSV is missing** (`MapGrid.cpp:15,31`, `MapGenerator.cpp:471,478`): `LOG_ERROR`, not `std::cerr`.
5. **Tests share temp folders** (`ResourcePathsTest.cpp:39,128`, `FallbackImagesTest.cpp:14`) and fail at random under `ctest -j`:
   one per test process.
6. Small: a missing `connections.txt` is OK for `--check` (`ContentTools.cpp:236`); one syntax error is printed two or three times;
   the catalog's errors come after their consequences (`ContentTools.cpp:346-357`).

Then: ctest, the 24 play scripts with their pictures against a build of main, `--check` on the three games, the story scripts of
every situation, a play-test by a person (the greyed-out *a conversation instead* and its hover text), and push or merge only when
the owner says so.

## First for the next content-check work

`--check` says OK to: a `warp` effect that lands outside its map or inside a tree; a trigger that waits for a map or NPC that doesn't
exist; a misspelled field of an NPC (`"thn"`).

## Decisions made on the way (not yet confirmed by the owner)

- ## Ruling: tasks run side by side
- | C | exit code 3 means Lost Property's --check no longer ends with 0 (its search tries every order and stops). Ruling: right, it isn't fully checked; the last line says why. Cost if wrong: one constant |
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
- TO RESUME: read final-review.md beside this file; dispatch ONE fix wave (its must-fix list + shared temp folders), one scoped re-review; then rebuild, ctest, 24 play scripts vs scratchpad/coord/scripts (or dumps from a build of main), --check x3, story scripts of all situations; then finishing-a-development-branch with every "Ruling:" line; ask before push/PR/merge. Then remove worktrees p42a-d and p42.
