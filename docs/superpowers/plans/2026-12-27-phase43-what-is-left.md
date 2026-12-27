# Phase 43: what is left

The phase is built, reviewed and merged. What its reviews found and left, and what a person still has to try.

## Found, not needed for the merge

1. **A `say` before something that opens is lost**: in one round a once-only trigger says a line and a later trigger opens a shop or a screen; the line is dropped
   with only a log warning, and the first trigger is spent (`AppDialogue.cpp`, `ProcessEvents`). Older than this phase. A `say` before a conversation is kept.
2. **A half step under a box when a prop is examined**: Z together with a new direction; `PropExamined` is only handled in the next step, so the player is drawn
   between two cells, or goes through a door first, while the text is open. Nothing is lost.
3. The shop's background still has the Poké Ball; nothing on it says buy or sell; an item's picture isn't fitted to its box (StudentCard).
4. If The Finals gets a shop, `--check` becomes INCOMPLETE until StudentCard and Axe_Item lose their `sellPrice` (the search can't sell).

## For a person to try

Walking through The Finals (the pause before people speak), F and I while walking, a blocked walk-up (2 s, then speech from afar), music through doors and
warps, a shop by keyboard, a 120 or 144 Hz screen.

## Decisions made on the way (not yet confirmed by the owner)

- Buying a thing emits `ItemObtained`, as finding it does. Cost if wrong: one call.
- A walk-up blocked for 2 s speaks from where the person stands. Cost if wrong: one constant or branch.
- Nobody arrives in the middle of the player's step. Cost if wrong: such talks start up to 20 frames later.
- Waiting events come before F and I, which wait for the end of a step. Cost if wrong: two lines to swap back.
- A sellable thing that a rule needs makes `--check` INCOMPLETE when a shop can be reached. Cost if wrong: 3 instead of 0 for such games.
- `menu_stops_world` is judged by timing: it fails safe if the walk gets faster. Cost if wrong: a blind check after a speed change.
