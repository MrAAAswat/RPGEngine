# Making content

How to add NPCs, clues, triggers and maps, and check them. Written for people and for AI
agents: every step ends with a command whose output says whether it worked.

## The tools

All of them run without opening the game window.

| Command | What it does |
| --- | --- |
| `RPGEngine --check` | Checks all content: NPCs, triggers, items, ids, maps, warps, display. Prints `file: where: problem` per problem; exit code 1 if there are any. `--check DIR` checks another `Resources/` folder. |
| `RPGEngine --story-report [FILE.md]` | For every flag, clue and item: what sets it, what reads it, what clears it. Lists flags that are read but never set (content nobody can reach) and a Mermaid graph. |
| `RPGEngine --map-text MAP` | Prints a map as text: `.` floor, `#` wall, `X` solid prop, `N` NPC, `i` item, `W` warp, and a legend with each NPC's id and first line. |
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
4. Check: `RPGEngine --check`, then `RPGEngine --map-text <Name>`.

(Phase 8 replaces the CSV files with maps drawn in the Tiled editor.)

## Before you commit

```bash
RPGEngine --check                      # no problems
RPGEngine --story-report | grep -A5 "## Problems"   # nothing unreachable
ctest --test-dir build/tests           # the same checks, plus everything else
```
