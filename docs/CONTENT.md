# Making content

How to add NPCs, clues, triggers and maps, and check them. Written for people and for AI
agents: every step ends with a command whose output says whether it worked.

## The tools

All of them run without opening the game window.

| Command | What it does |
| --- | --- |
| `RPGEngine --check` | Checks all content: NPCs, triggers, items, ids, maps, warps, display. Prints `file: where: problem` per problem; exit code 1 if there are any. Lines starting with `warning:` don't count as problems. `--check DIR` checks another `Resources/` folder. |
| `RPGEngine --story-report [FILE.md]` | For every flag, clue and item: what sets it, what reads it, what clears it. Lists flags that are read but never set (content nobody can reach) and a Mermaid graph. |
| `RPGEngine --map-text MAP` | Prints a map as text: `.` floor, `#` wall, `X` solid prop, `N` NPC, `i` item, `W` warp, and a legend with each NPC's id and first line. |
| `RPGEngine --map-image MAP` | Draws the map as the game does into `mapview/<Map>.png`, with invisible walls, doors, warps, coordinates and a legend of the ids used. `MAP` can be the map's CSV file, or `all`. Prints each problem with its file, line and column; exit code 1 if there are errors. Options: `--out PATH`, `--scale 1..8`, `--plain` (art only), `--no-grade` (colour). |
| `RPGEngine --map-view MAP` | Opens a window with the same picture. It redraws when you save the map or its data. `--screenshot FILE` saves the window as a PNG and quits. |
| `RPGEngine --map-palette` | Draws every id you can place, at its real size around its anchor cell, into `mapview/palette.png`, and lists the free ids. |
| `RPGEngine --schema Resources/schemas` | Regenerates the JSON Schemas after a rule kind is added or changed (a test fails until you do). |
| `RPGEngine --script tests/play/X.play --hidden` | Plays a script and checks what happens on screen (see `include/PlayScript.hpp`). |

`npcs.json` and `triggers.json` start with `"$schema"`, so VS Code (and other editors that read
JSON Schema) autocompletes condition and effect names, shows what each one does, and underlines
mistakes as you type.

## Words

- **Flag**: a named yes/no fact about the story (`took_case_file`). Set by effects, read by conditions.
- **Clue**: an id in the Casebook (`torn_newspapers`), added once with `add_clue`.
- **Condition**: a check, such as `{"flag": "met_ta1"}`. A list means all must hold; `any`, `not` combine them.
- **Effect**: a change, such as `{"set_flag": "x"}`, `{"give_item": "StudentCard"}`, `{"say": "..."}`.
  `{"if": [...], "then": [...], "else": [...]}` picks one branch.
- **Event**: something that happened (`MapEntered`, `NpcTalkedTo`, `DialogueEnded`, `ItemObtained`,
  `FlagChanged`, `ClueAdded`). **Triggers** react to events.

The full list, with arguments, is in `Resources/schemas/*.schema.json` (generated from the code).

## Recipes

### An NPC who says different things as the story moves on

In `Resources/data/npcs.json` (the first `dialogue` entry whose `if` holds is said):

```json
{
  "id": 141,
  "texture": "Student1",
  "dialogue": [
    { "if": [{ "flag": "questioned_witness" }], "lines": ["I told you everything I know."] },
    { "lines": ["I saw someone by the library at midnight.", "Tall. Grey coat."] }
  ],
  "then": [{ "set_flag": "questioned_witness" }]
}
```

Then place `141` in a map's `_props.csv` at the spot where the NPC stands. Check:
`RPGEngine --check` and `RPGEngine --map-text <Map>` (the NPC shows as `N` with its id).

### Questioning someone gives a clue

Make the NPC set a flag (above), then turn the flag into a clue in `triggers.json`:

```json
{
  "id": "clue_grey_coat",
  "on": "FlagChanged", "flag": "questioned_witness", "value": true,
  "once": true,
  "then": [{ "add_clue": "grey_coat" }, { "say": "Noted: a tall figure in a grey coat." }]
}
```

Check: `RPGEngine --story-report` lists `grey_coat` as set by the trigger. To see it in the game,
a play script can do `flag questioned_witness` and `expect modules.casebook.clues ["grey_coat"]`
(see `tests/play/clues.play`).

### Something happens the first time the player enters a place

```json
{ "id": "first_visit_study", "on": "MapEntered", "map": "Study", "once": true,
  "then": [{ "say": "The study smells of cold pipe smoke." }] }
```

### A door that needs an item

An NPC (a guard, or a prop-like NPC such as the tree) that disappears once a flag is set:

```json
{
  "id": 142, "texture": "Security1",
  "visibleIf": [{ "not_flag": "archive_open" }],
  "dialogue": [{ "lines": ["The archive is closed.", "Unless you have a key."] }],
  "then": [{ "if": [{ "has_item": "ArchiveKey" }], "then": [{ "set_flag": "archive_open" }] }]
}
```

`ArchiveKey` must exist in `items.json` (`--check` says so if it doesn't).

### A map

1. `Resources/maps/<Name>_ground.csv` (tile ids from `tiles.json`) and `<Name>_props.csv`
   (`-1` for nothing; prop, NPC or item ids). **Both the same size**: pad with `-1`.
2. Doors in `Resources/maps/connections.txt`: `From x y -> To x y`, one line each way.
3. Music in `Resources/data/bgm_mapping.json`.
4. Check: `RPGEngine --check`, then look at it: `RPGEngine --map-image <Name>` (or
   `--map-text <Name>` for a text version).

#### Seeing the map from VS Code

Build the game first (`cmake --build build -j4`); the tasks use `build/RPGEngine`. When VS Code
asks, trust the folder (tasks don't run otherwise) and install the recommended extensions.

**The viewer window.** Open a map's CSV and click **Map viewer** in the status bar at the bottom
(the button comes from the recommended *Tasks* extension, `actboy168.tasks`; without it, use
*Terminal → Run Task… → `map: open viewer`*). Keep the window beside VS Code:
- it redraws within a second of saving the CSVs, the data JSONs or an image on the map;
- point at a cell to see its `x, y` and what is there; mouse wheel zooms, dragging moves;
- click a line under **Problems** to go to its cell;
- a half-typed cell keeps the last good picture up until the next save;
- clicking the button on another map switches the same window to it.

It runs a copy of the game (`build/viewer/`), so you can rebuild the game while it is open. Close
and reopen it to use the new build.

**The picture file**, when you would rather stay inside VS Code:

1. Open `Resources/maps/<Name>_props.csv` (or `_ground.csv`).
2. *Terminal → Run Task… →* **`map: preview this map`**. For a shortcut, add this to your own
   `keybindings.json` (*Preferences: Open Keyboard Shortcuts (JSON)*):
   ```json
   { "key": "ctrl+alt+m", "command": "workbench.action.tasks.runTask", "args": "map: preview this map" }
   ```
3. Open `mapview/<Name>.png` beside the CSV. It reloads each time you run the task.
4. Mistakes are listed in the **Problems** panel; click one to jump to the cell.

Other tasks: `map: preview all maps`, `map: palette`, `content: check`.

How to read the picture:

| Mark | Meaning |
| --- | --- |
| red tint | the player can't walk here |
| red stripes | an invisible wall (`999`) |
| blue `D` | the invisible door (`990`) |
| gray stripes with a number | another invisible prop, such as `24` |
| green `> MAP x,y` / green ring | a warp starts / lands here |
| yellow strip | what an NPC with line of sight sees |
| `?` on an NPC | it is there only when its `visibleIf` holds |
| dashed box with a number | an NPC with `"visible": false` |
| red box with a number | an id that doesn't exist |
| solid magenta | an image the game can't draw |

**Choosing an id.** In `mapview/palette.png` the yellow square is the **anchor**: the CSV cell you
type the id into. A big prop is drawn around it (from its centre, plus its `offsetX`/`offsetY`), so
the palette shows which cells it will cover. A red corner means the prop itself blocks its anchor
cell; block the other cells with `999`.

**Walls around a big prop.** Place the prop, run the preview, and see which cells it covers. To type
many `999`s at once, use VS Code's column selection (Shift+Alt+drag).

**Coordinates.** Every picture, message and `connections.txt` uses `x, y` from 0. Messages about a
CSV also give `line, field` from 1, as the editor shows them.

**Don't use Rainbow CSV's *Align* or *Shrink*.** They rewrite every line of the file.

(Phase 8 replaces the CSV files with maps drawn in the Tiled editor.)

## Before you commit

```bash
RPGEngine --check                      # no problems
RPGEngine --story-report | grep -A5 "## Problems"   # nothing unreachable
ctest --test-dir build/tests           # the same checks, plus everything else
```
