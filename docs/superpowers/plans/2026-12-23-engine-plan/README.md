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
- **Phase 34, the non-programmer pack (B9), is half done** on `phase34/novice-pack`. Its code is
  written and **not committed** (it is in the working tree):
  - `SpriteImport` (PNG files to `npcs/<Name>_<Dir>[2|3].png`, exact case, a name that differs from
    pictures there only in case refused, missing directions explained, sizes checked against 16x24, a
    down picture required), `FriendlyErrors` (npcs.json's, triggers.json's and zones.json's messages
    in plain words), `MapEditor::Plainly` (status lines without ids or paths);
  - in the studio: **Import pictures...** (People tab, the New person form, files dropped on the
    window, `--import DIR`), the pictures form in `MapForms`, `MapViewerModel::ImportSprites` (one
    undo step through the journal); **View > Simple mode** (`EditorShell::AddSwitch`, remembered in
    studio.ini; `--simple`): no ids, file paths or "999" in the map, palette, inspector, person
    window, Problems and Story panels, problems in plain words;
  - tests `SpriteImportTest` (7) and `FriendlyErrorsTest` (3).
  - It builds with no new warnings. **ctest: 621 of 622 pass**; `SpriteImportTest.NamesAreExactCase`
    fails only because its expected set leaves out the fixture's own `Chief_Down.png` and
    `Grant_Down.png`: compare only the names that start with `Janitor`.
- **Left for phase 34:** that fix; `--check`; every play script and `--compare-dumps` against phase
  33's dumps (none should change: simple mode is off by default; the dumps of phase 33 were kept
  outside the repo, so if they are gone, run the scripts on a build of `phase33/anim-clock` first);
  Lost Property and the sample game; screenshots of the pictures form
  (`--map-view StartLab --edit --import FOLDER --screenshot FILE`) and of simple mode (`--simple`);
  then CLAUDE.md (the editor's import and simple mode, `FriendlyErrors`), the README roadmap row,
  the DETECTIVE_PLAN entry, a CONTENT.md recipe ("A look from your own pictures"), a PROGRESS row,
  and the commit.
- **Then phases 35 to 41**, in order (PLAN.md §1 and the reports): 35 the dialogue canvas (C9),
  36 the batched renderer (A6), 37 static ground (A7), 38 `App::Step`/`Draw`, a frame pacer, a
  virtual framebuffer and `--window`, 39 a developer overlay, 40 the in-game story pane, 41 lighting
  and particles.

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
