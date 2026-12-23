# Map editor: design (phase 4.9)

**Why.** Maps are typed as ids into CSV files. The viewer shows the result, but a big prop is drawn
around one cell and needs invisible walls typed around it by hand: 59% of the filled props cells are
`999`s. The owner asked to pick a registered prop in the viewer, place it on the map and have the CSV
updated, and to add new props from the same window.

**The owner's decisions (2026-12-19).** Build it now, before dialogue trees, in two steps; every action
is saved at once, with undo and a safety copy instead of a Save button; Tiled (phase 8) stays an option
until one real room has been made with this.

## Approaches considered

| Approach | Why (not) |
| --- | --- |
| **Edit mode in the map viewer, writing the CSV** (chosen) | Placement, footprints, checks and redraw on save already exist. The files keep their format, so the game, the checks and git are unchanged. |
| Tiled now | Needs tilesets, a loader, a converter and a trial first; big props drawn from their centre are untested in it. |
| An editor inside the running game | Needs a new game screen and the game's state; a mistake can't be seen next to the checks. |

## Goals and limits

- Placing, deleting and walling a prop without typing an id. The CSVs stay the only truth.
- It never destroys work silently: nothing is overwritten that the user didn't select.
- Not here: new NPCs or items, removing rows or columns, animation. (Later: placing NPCs and items that
  are already in npcs.json and items.json came with the Select tool's drag, branch `editor/move-and-npcs`;
  new NPCs came in phase 17, decided by the owner on 2026-12-23: the **+ New person...** form, `NpcEditor`.)

## Step A: place (this pull request)

**Edit** in the toolbar turns the mouse into a tool. Left uses the tool, middle or right drag moves the
map, the wheel zooms. **walls** is always shown while editing.

| Tool | What it does |
| --- | --- |
| Ground | Added 2026-12-19, at the owner's request after trying step A. Choose a tile, drag to paint the ground layer; **fill the area** changes every joined cell with the same tile; Alt+click takes a tile from the map; "no tile" removes it. A tile outside the map makes both layers bigger, as one undo step (owner's request, 2026-12-19). At the left or the top that gives every cell a new number, so it is refused while `connections.txt`, a warp effect or a patrol names cells of the map; renumbering those files was judged too easy to get wrong. |
| Select | Click the art of a prop, NPC or item, or an invisible cell. Click again for the next one behind. Shows its id, its cell, its walls; **Delete**, **Wall green**. |
| Place | Search the list (pictures, ids, names; the invisible door by name), choose, click cells. The prop stays in hand. Its art and footprint follow the mouse. |
| Walls | Drag to write `999`. A stroke that starts on a `999` removes `999`s. |

Rules:
1. A prop goes only on an empty cell. One exception: a solid prop may replace a `999`.
2. No solid prop, wall or blocking ground tile on a cell where a warp starts or lands.
3. A prop's **own** walls are the `999`s under its art and under no other prop's art. Deleting it can
   take those along (a checkbox, on by default). Shared walls always stay.
4. **Wall green** fills the empty cells that the prop covers and the player can walk on. The panel says
   to leave them for things one walks behind, such as trees.
5. After a delete the message names the NPCs, items and doors left on the prop's cells, and says if its
   cell, under another prop's art, can now be walked on.
6. Doors and warps never change by themselves; broken ones show under Problems.

Files:
1. One finished action is one write and one undo step. Only the changed fields' characters change; a
   temporary file is renamed over the CSV.
2. Just before a write the file is compared with what was read. If it differs, nothing is written and
   the map is read again.
3. Editing is off unless the picture is current: a half-typed data file or CSV keeps the old picture,
   and then the window names the file to fix.
4. Before the first change to a map after it was read, its CSV is copied to `mapview/backup/` with the
   date and time. If that fails, nothing is written.
5. Each layer is its own file, but undo goes back through both in the order things were done. An outside
   change to one layer ends only that layer's steps.
6. Undo is kept per map until the window closes. **Undo all** goes back to the map as it was read.
7. (Phase 15.) Whole files (`props.json`, `tiles.json`, `connections.txt`, and later the other data files)
   are steps of `EditJournal`, in the same undo as the map's cells. A step may change several files, all or
   none; each file is copied to `mapview/backup/` before its first change; an outside change to a file ends
   only the steps that touched it. A file step made in one map is undone there; if a later one from another
   map comes first, undo says so.

Code (the first three have no window and are tested): `SafeFile` (compare, write, rename),
`MapDocument` (the CSV's text, one field at a time, with undo), `MapEditor` (the rules above, as pure
functions from a `Scene` to cell changes and a message), `MapViewerModel` (joins them to the picture),
`MapEditPanel` (the list and the selection).

## Step B: new maps, props and tiles

Built 2026-12-19, on the same branch, after the owner asked for ground tiles and new maps too.
- **New map:** name (letters, digits, `_`; not one that exists in any case), 1-200 cells a side, a floor
  tile. Makes both CSVs, never replaces a file. **Copy "Map x y"** gives a cell's coordinates.
- **Warp** (2026-12-21): two clicks, one per end, perhaps in two maps. A click on a door means the cell in
  front of it (below first); on a cell next to a door, that door; on an empty cell or a wall, a new door.
  Writes both directions at the end of `connections.txt`. In undo since phase 15 (`EditJournal`), as are
  new and changed props and tiles; **Remove** takes both lines out. Undo refuses to renumber a map's cells while warps name them.
- **New tile:** the same form without a name or a position; the picture must be 16 x 16.
- **Not built:** Swap. (Move came later: the Select tool drags a prop, NPC or item with its own walls.)

The form for props, as designed:

A form: image from `Resources/props` (unregistered first; it says which folder to copy a picture into),
a required unique name, a kind (flat on the floor: walkable, depth 0.3; stands up: solid, 0.8 dynamic;
stands up but can be walked through), and a position dragged in whole art pixels. Ids 600–899. The entry
is inserted as text and the result parsed before writing. The form can reopen a prop it made. **Move**
comes here if there is room; **Swap** waits until someone misses it.

## Before step A merges

A person uses it on a real map, including once with unsaved text in the same CSV in VS Code.
