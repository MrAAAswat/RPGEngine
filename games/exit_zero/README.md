# Exit Zero

Your sister says she's at Exit 0. The map of Sanchuan Main goes from 1 to 43.

A whole game without C++ (`Resources/data/game.json`): eight maps of one big station, and three missions in any order.

```bash
build/games/data/RPGEngineStudio --game games/exit_zero                                  # play it
build/games/data/RPGEngineStudio --game games/exit_zero --map-view Concourse --edit      # change it
build/games/data/RPGEngineStudio --export games/exit_zero --to dist                      # give it to somebody
```

## The station

| Map | What it is | Joined to |
| --- | --- | --- |
| `RedPlatform` | where the game starts | `Concourse`, `Passages` |
| `Concourse` | the hall: information, the big clock, the north corridor with four shutters | both ends of `Mall`, `Passages` twice, `RedPlatform`, `GreenPlatform`, `OldPassage` |
| `Mall` | streets of shops, the cat clock, noodles | `Concourse` twice, `BluePlatform`, `Passages` |
| `Passages` | the maze. A line on the floor leads somewhere; a way without one is a dead end or a short cut | everything but the old part |
| `BluePlatform`, `GreenPlatform` | | `Mall` / `Concourse`, and `Passages` |
| `OldPassage`, `Plaza` | behind the third shutter: the old way out, and Exit 0 | |

The stripe on a wall is the line it leads to; orange, with an H, is the hall. Yellow help points say what is still missing.

## The missions (spoilers)

Each gives one thing that the third shutter needs, and each has a choice that shows at the end.

| | Who | Gives | The choice |
| --- | --- | --- | --- |
| The painter's arrows | Old Gu, at the crossing in `Passages`. Red: under a poster on `RedPlatform`. Blue: the kiosk's change tray in `Mall`, for a hot coffee from `Passages`. Green: the far end of `GreenPlatform` | a map: which shutter | hung up again, they show the way through `OldPassage`, and he comes to Exit 0 |
| Two clocks | Shen under the clock in the hall, Tao under the one in the mall, and a word | the key | if she hears about the green trains, they both come |
| The wrong case | Hana in `Mall`, Mr. Ide asleep on `BluePlatform` | a pass: by the guard | he can be asked along |

**The end.** Once Lin is found she asks "Noodles?". "In a minute." leaves the station open to walk around in; "Noodles." is the ending, whose
pages say what became of Gu, of Shen and Tao, and of Mr. Ide, each one way or the other (`noodles` in `story.json`).

Nothing can be lost for good but the other side of a choice. `--check` says `INCOMPLETE` (exit code 3), because three missions
in any order are more orders than its story search plays; with two of them already done, the search plays each to its end, and the
ending can be reached from everywhere.

## Pictures and music

- **Pictures** are drawn by `tools/draw_art.mjs` with [Pixelbolt](https://github.com/skulitom/Pixelbolt) (MIT; made with 0.27.0, Node 20 or
  newer): `people.mjs` (one body, dressed as nineteen people and the player, four ways, three steps), `station.mjs` (tiles, props, items,
  the text boxes and the title page), `pixelbolt.mjs` (the palette). Change the scripts, not the PNGs. `sheet.mjs` puts pictures side by side to look at.
- **Music**: `tools/make_music.mjs`, four tunes made of sines and noise.
- **The maps and data** are written by `tools/build_maps.mjs` (with `content.mjs`, the words and missions) while the look is being redone
  (`docs/MAP_DESIGN.md`): `node tools/build_maps.mjs Resources`, after `draw_art.mjs`. **It writes over anything changed in the editor.** Once the
  layout is settled the script goes and the editor takes over.
- **Walls and stairs** of the new look are in `tools/kit.mjs`; a map uses them with `kit = true`. So far only `Concourse` does.
- **The font** is the starter's, Atkinson Hyperlegible (`Resources/Fonts/OFL.txt`).

## Play scripts

`arrows_first.play` and `case_first.play` play it all in two orders with opposite choices; `doors.play` goes through every door both ways, `doors_held.play` with the key held down.
