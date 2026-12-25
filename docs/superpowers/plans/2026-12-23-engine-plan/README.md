# The engine plan: phases 11 to 41

The plan for the new direction (a friendlier editor, quest flags on NPCs, a story graph of situations,
faster drawing), written on 2026-12-23 by a lead agent from three analyses, each reviewed until it
scored over 90 of 100, and the record of building it. `docs/DETECTIVE_PLAN.md` has the decisions and
what each finished phase did; this folder has the plan those phases follow.

- `PLAN.md`: the one implementation plan. §1 is the roadmap (a row per phase: branch, step, lane,
  what it needs, tests), then each phase's gates, and §4 the defaults chosen for the questions the
  owner hadn't answered.
- `A-rendering-report.md` (steps A1-A10), `B-editor-report.md` (B1-B10), `C-story-report.md`
  (C1-C10): the designs the phases point at. Phase 36 is A6, phase 35 is C9, and so on (PLAN.md §1).
  They name their artefacts as `analysis/A/...`; only the timing scripts were kept, in `measure/`.
- `PROGRESS.md`: what each phase built, its commit and how many tests passed after it.
- `measure/`: the stress maps and timing scripts. On a copy of `Resources/`, `mkstress.py COPY` adds
  NTUT with 100 to 1,000 extra NPCs and `mkbig.py COPY` the plain BIG100 and BIG200 maps; run a script
  with `RPGENGINE_RESOURCE_DIR=COPY ./build/RPGEngine --script measure/u_big200.play --hidden --perf`.
  `loadtime.sh LABEL` times NTUT round trips.

## Where it stands (2026-12-25)

- **Phases 11 to 33 are done**, each committed on its own local branch, each branch started from the
  one before (`phase11/editor-safety` ... `phase33/anim-clock`); `fix/cave-save` is separate. None is
  pushed or merged: whether to push them to `MrAAAswat/RPGEngine` and open pull requests is the
  owner's call, still to be asked.
- **Phases 34 to 41 are done** (2026-12-25), one branch each, each started from the one before:
  `phase34/novice-pack` ... `phase41/lights-particles` (PROGRESS.md has each commit and test count;
  680 tests after phase 41). Phases 35-41 were built in parallel by agents, each in a worktree under
  `.worktrees/` (git-ignored locally through `.git/info/exclude`, each with its own copy of `PTSD/lib`
  and its own `build/`), then rebased into one chain in plan order and verified together: every play
  script passes, and the dumps are those of phase 34 except the Settings screen's three new rows
  (phase 38) and the new scripts' own; they are the same with `--overlay` and at `--window 1920x1080`.
- **What a person must still check** (scripts can't): the feel of walking at 60, 120 and 144 Hz,
  resizing, fullscreen and vsync (38); the overlay's F1 and its mouse use, the story pane's set up
  button (39, 40); the lamp's flicker and the dust in woodB1 (41); the editor's mouse work (the
  pictures form and file drops, 34; the dialogue canvas, 35; and the earlier phases'); the game on
  another GPU (36 matches this Intel GPU's texel rounding exactly; another may differ at texel edges).

## Rules kept while building it

- One branch per phase, started from the previous phase's branch; each phase verified (build with no
  new warnings, ctest, `--check`, every play script, `--compare-dumps`, Lost Property and the sample
  game) and committed with its CLAUDE.md, README, DETECTIVE_PLAN and CONTENT.md changes.
- Nothing is pushed and no pull request is opened without asking the owner.
- `Resources/maps/wood_props.csv` stays out of every commit: someone placed prop 58 in it with the
  editor on 2026-12-23 (its copy from before is in `mapview/backup/`). `stash@{0}` (the owner's map
  edits from before the cave and editor fixes) is left alone.
- At the end, list what needs a person to check by hand: the feel of drawing and walking at 60 Hz and
  more, sound, and the editor's mouse work (drag and drop, rectangle selection, the zone tool, Play
  this situation, the pictures form).
