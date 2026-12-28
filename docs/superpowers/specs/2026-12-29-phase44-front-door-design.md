# The front door: RPGEngine Studio (phase 44)

Status: **draft, waiting for the owner's approval.** The owner chose approach A on 2026-12-29.

## What and why

Today a new game needs C++, CMake and a terminal, so nobody new can start. Phase 44 adds one program, **RPGEngine Studio**, that somebody opens to
make, edit, play and give away a game, without C++ or a terminal.

**Who it is for** (proposed; the owner chose A without correcting it): somebody who doesn't program, such as a classmate. **In the first hour** they
make a game of two rooms with a person to talk to, play it, and give a friend a folder that runs. Everything it does is also a command, so agents and
the owner use the same thing.

**This widens the plan's direction** ("build only what the detective case needs"), which the owner accepts by choosing A. The Finals stays the game the
engine is proved on.

## Goals

1. From opening the Studio to walking about in a new game of one's own: under two minutes, no file opened by hand.
2. A game that is only data: title, start and saves in `game.json`, nothing compiled.
3. Export makes a folder that runs on another computer without anything installed: Windows 10 (2019) or newer; on Linux the same release of the
   distribution or a newer one (the C++ runtime is linked in, and the note says so).
4. Every button is a command with the same result, and says what went wrong in words.

**Not in this phase:** games' own screens and rules without C++ (a notebook, an accusation); new conversations and "when this happens" from the studio
(the next phase); export to another system, the web or phones; a public release; updating games made with an older Studio beyond what the engine reads
anyway; signing the program (Windows may warn a friend about an unknown publisher; the export's note says so).

**It has failed if** a new game carries The Finals' pictures, words or code; if the Studio ever deletes or overwrites somebody's work; or if an exported
game needs the Studio, or files outside its folder.

## Approaches

| | | Trade |
| --- | --- | --- |
| **A. One separate program (chosen)** | `RPGEngineStudio`: the start screen and the editor, with a small player for exports | One thing to open, The Finals untouched; more to build and package |
| B. Inside The Finals' program | The start screen in `RPGEngine` | Least code, but every game would carry the detective's |
| C. Commands only | `--new`, `--play`, `--export` | Quickest, but no help to somebody who doesn't program |

## What people see

```
+- RPGEngine Studio -------------------------------------------+
|  [ New game... ]     [ Open a folder... ]                    |
|                                                              |
|  Your games                                                  |
|   The Old Library    Documents/RPGEngine Games/The Old Li... |
|                      [ Edit ]  [ Play ]  [ Export... ]       |
|   Two Rooms          can't be found        [ Take off list ] |
|                                                              |
|  The Old Library was exported to ...       [ Show the folder ]|
+--------------------------------------------------------------+
```

- **New game...** asks for a title and a place (proposed: `Documents/RPGEngine Games/<title>`), makes the game and opens it in the editor. A folder that
  exists and isn't empty is refused.
- **Open a folder...** the system's folder window; on Linux `zenity` or `kdialog` if there, else the path is typed. A folder can also be dropped on the
  window. It takes the game's folder or the `Resources` in it. A folder without `game.json` is refused, with the reason.
- **Edit** opens the studio of today (`--map-view`) on the start map, editing on, in simple mode the first time. **Play** starts a normal game with its own
  saves. Play's saves are the author's
  own (`My Game/mapview/saves/`), so trying the exported game never touches them. Both are windows of their own; the start screen stays open. Editing a game that is already open brings that window forward, as today.
- **A game that can't start** still opens: with a wrong start map, **Edit** opens the first map, says so under Problems, and **The game starts here** mends it.
  A `game.json` that can't be read is shown on the start screen with its line and **Mend...**, which writes a new one and keeps the broken one in
  `mapview/backup/`.
- **A copied folder** opened while the first is on the list is offered saves of its own (a new `saves` name).
- **Export...** asks where. It runs `--check` first: problems are listed in plain words, with **Export anyway**; warnings and "not everything was checked"
  don't stop it. Then it says where the folder is.
- **Take off list** only forgets the game; it never touches its files. The start screen can delete nothing.
- In the editor, a cell's right-click menu gets **The game starts here** (one undo step, in `game.json`). Title: **Game...** in the editor's menu bar, with the
  title and whether the start menu has a bag and money.

## How it works

**A game's folder.** `My Game/Resources/` holds what the engine calls its root (`data/`, `maps/`, `npcs/`, ...); `My Game/mapview/` the editor's backups,
layout and test plays (the Studio works in `My Game/`, so today's relative `mapview` lands there).

**`Resources/data/game.json`:**

```json
{ "title": "The Old Library", "saves": "the-old-library-3f9a",
  "start": { "map": "Room1", "x": 2, "y": 3 }, "bag": true, "money": false }
```

`saves` is the name of its folder for saves. It is made once, with four random characters, so two games with one title don't share saves and a new title
doesn't lose them. `title`, `saves` and `start` must be there. It is read with `Fields` (errors name the field), has a schema, and `--check` judges it: a
start map that doesn't exist, a start cell nobody can stand on.

**The game without C++** is `DataGame`, a `GameDefinition` that reads `game.json`; it has no modules, screens or rules of its own. The Studio and the
player are the engine's `main` with `DataGame` linked in. The sample game becomes a `game.json` played this way, and its C++ class goes. The Finals and Lost Property stay as
they are. A `game.json` whose game can't start opens a window that says what is wrong, never the start screen or a crash.

**Two programs from the same code**, though people only open one:

| Program | Started | It is |
| --- | --- | --- |
| `RPGEngineStudio` | with nothing | the start screen |
| | with `--game FOLDER`, and any option of today | that game edited (`--map-view`), checked, scripted, or played |
| `RPGEnginePlayer` | with `Resources/data/game.json` beside it | that game, and nothing else: no editor, no `--new`, no `--game`. This is what Export copies |

The player opens no console window. The Studio prints for its commands, so it is a console program, which lets go of its console when it was opened by a
double click (the console may flash). Edit and Play start the Studio again with `--game`, so one process only ever has one game, as the engine's paths need.
The Studio's folder has `starter/` and the player's program beside it.

**Paths.** Every path given on the command line is taken from the folder the caller is in, and made absolute before the Studio goes to work in `My Game/`.
Neither program looks in the source tree for `Resources/` or shaders, as today's programs do as a last resort: a missing file must show here, not at a friend's.

**Commands:** `--new FOLDER [--title T]`, `--game FOLDER`, `--export FOLDER --to OUT [--anyway]`. Exit codes as `--check`: 0 done, 1 problems, 2 wrong options.

**New** copies `starter/` under a temporary name beside the goal, writes `game.json`, and renames it: no half-made games. **The starter** (`games/starter/`):
two rooms joined by a door, one person with a line to change, a tune; some props, people and tiles to place. Its pictures and tune come from Lost Property's
`draw_art.py` (drawn by this repo's own code), without that game's words, story or coloured looks. `--check` must give 0 with no warnings.

**Fonts.** The menus ask for `Fonts/text.ttf` and `Fonts/menu.ttf`, and take today's `power clear.ttf` and `micross.ttf` if those aren't there, so The Finals'
pictures don't change. The starter ships one font under the SIL Open Font License or CC0, with its licence beside it. Which one is the builder's choice: it has
to be readable at 22 to 34 pixels, have Latin letters with accents, and fit the boxes of the starter's screens. Chinese text in games isn't promised here: a
font with it is several megabytes; an author can put their own at `Fonts/text.ttf`. The start screen shows titles and paths in any letters with a font of the
system's, if there is one.

**Export** makes `OUT/<title>/`: the player renamed to the title, `Resources/`, the shaders, `READ ME.txt` (how to start it, the publisher warning, the
licences). Not `mapview/`, backups or saves. Letters a file name can't have are replaced. It is built under a temporary name and renamed. It never
replaces anything: if the name is taken, the folder is called `The Old Library 2`, and so on. If `assets-from.txt` names another
folder, the pictures used from there are copied in and the file left out. A Debug build says that the export is large and slow.

**The list of games** is `studio.json` in the Studio's own user folder: paths, the last opened first; titles are read from each `game.json`.

**Pieces** (all but the last without a window, each with its own tests): `DataGame`, `GameFolder` (new, open, what is wrong with a folder), `GameExport`,
`RecentGames`, `StartScreen` (ImGui, a tool window like the story view, with `--screenshot`).

## Safety and checks

- Nothing outside the new or exported folder is written, except `studio.json`. Disk full, no permission, a path too long: a sentence, and no half folder left.
- The Finals and Lost Property: every picture and test as before.
- Tests: each piece; `--new`, `--check`, a play script and `--export` in a row in a folder named `Café 中文`, then the **exported program run by script from
  another place, with the original folder gone**, checking that its files and shaders came from its own folder. The same on Linux in CI.
- `docs/CONTENT.md` gets "Make a game"; README's first page starts with the Studio.
- Before merging: the owner makes a game from nothing. Then, as agreed before, three people who don't program try it, which decides what comes next.

## Order of work

1. `game.json` and `DataGame`; the sample moves onto it; `--game`. 2. The starter, the fonts, `--new`. 3. `--export`. 4. The start screen and the editor's two
additions. 5. Packaging the Studio (a zip of its own beside The Finals'; made
by hand and kept by CI for testing, not attached to a release), documents, the owner's trial. Steps 1 and 2's art can go side by side, then 3 and 4.

## Left to the builder

The font; the starter's rooms and words; names of classes and files; the start screen's look within the sketch above.
