#pragma once
// The rules of the map editor (docs/superpowers/specs/2026-12-19-map-editor-design.md):
// what a click does to the props layer. Pure functions from a Scene to the
// cells to change and a message; MapDocument writes them.
#include "MapCatalog.hpp"
#include "MapDocument.hpp"
#include "MapPreview.hpp"

#include <nlohmann/json.hpp>

#include <string>
#include <vector>

struct MapEdit {
    std::vector<CellChange> cells;   // none: refused, or nothing to do
    std::string message;             // what is done, or why not
    bool ground = false;             // the cells are of the ground layer, not the props layer
    Margins grow{};                  // first make both layers this much bigger; `cells` are counted after it
};

namespace MapEditor {
// What can be placed and matches `search` (part of the id, the name or the
// image's file name, in any case): props, NPCs and items on the ground, by id.
// Invisible walls have their own tool.
std::vector<const CatalogEntry*> Placeable(const MapCatalog& catalog, const std::string& search);
// "308 LabTable"
std::string Name(const MapCatalog& catalog, int id);
// `message` for simple mode: each Name in it said as its DisplayName ("placed 103 Chief at
// 4,5": "placed Chief at 4,5"), and brackets that hold a file's path left out.
std::string Plainly(const std::string& message, const MapCatalog& catalog);

// The editor's palette has a tab for each kind of thing.
enum class PaletteTab { PEOPLE, PROPS, ITEMS, TILES };
PaletteTab TabOf(const CatalogEntry& e);
const char* TabName(PaletteTab tab);   // "People"
// What a person would call it: an NPC's or an item's name; a prop's comment
// unless it is written like a constant (PROP_PC), in which case its picture's
// file name in words ("Filing cabinet"); a tile's picture in words. An NPC
// without a name is called by its picture.
std::string DisplayName(const CatalogEntry& e);
// "FilingCabinet.png" -> "Filing cabinet", "NTUT_Ball" -> "NTUT ball", "Water1" -> "Water 1"
std::string Words(const std::string& fileName);
// The tab's entries that match `search` (as Placeable does, and by DisplayName), by name, then id.
std::vector<const CatalogEntry*> Palette(const MapCatalog& catalog, PaletteTab tab, const std::string& search);

// The ground tiles that match `search`, by id.
std::vector<const CatalogEntry*> Tiles(const MapCatalog& catalog, const std::string& search);
constexpr int NO_TILE = -1;
// One stroke of the ground brush: gives its cells ground tile `id`, or no tile.
// One the player can't walk on stays off the cells warps use. A tile outside
// the map makes the map bigger. To the left or the top that moves every cell, so
// it is refused when something names them: `named` says what, "" if nothing does.
MapEdit PaintGround(const Scene& s, const MapCatalog& catalog, int id, const std::vector<glm::ivec2>& stroke,
                    const std::string& named = "");
// The cells joined to (x, y), side by side, that have the same ground tile.
std::vector<glm::ivec2> SameGround(const Scene& s, int x, int y);

// Puts prop, NPC or item `id` in a cell that is empty or, if it is solid, holds a wall.
MapEdit Place(const Scene& s, const MapCatalog& catalog, int id, int x, int y);
// Moves what is in cell `from` to `to`, by the same rules as Place; with
// `withWalls`, its own walls (WallsUnder) go with it, by the same step. One
// edit, so one undo. Nothing to do if `to` is `from`.
MapEdit Move(const Scene& s, const MapCatalog& catalog, glm::ivec2 from, glm::ivec2 to, bool withWalls);
// What to add to the message of an edit that places, moves or deletes NPC `e`
// (nothing for anything else): `elsewhere` are the other places it stands,
// "NTUT 12,54". The same NPC in two places is two copies of one person; one
// deleted from its only place is gone from the game.
std::string NpcNote(const CatalogEntry* e, const std::vector<std::string>& elsewhere, bool deleting);
// What to add to the message of an edit of the props layer that takes away what
// a trigger of triggers.json waits at by x and y (PropExamined): "; the trigger
// "professors_desk" waits for cell 1,1 to be examined, and nothing is there now:
// change its x and y in triggers.json". "" if it leaves those cells alone.
std::string TriggerNote(const nlohmann::json& triggers, const Scene& s, const MapEdit& edit);
// One stroke of the wall tool: writes 999 to its empty cells, or removes its
// 999s if it starts on one.
MapEdit PaintWalls(const Scene& s, const std::vector<glm::ivec2>& stroke);

// The cells whose ids a click on (x, y) can mean: those whose art is there, front
// first, then the cell itself if it holds something.
std::vector<glm::ivec2> Pick(const Scene& s, int x, int y);
// The one to select: the one after `current` if that is among them, else the first; (-1, -1) if none.
glm::ivec2 PickNext(const Scene& s, int x, int y, glm::ivec2 current);

// What the id in cell (x, y) covers; only the cell itself if it has no art.
Footprint FootprintIn(const Scene& s, int x, int y);

struct Walls {
    std::vector<glm::ivec2> own;      // under this prop's art and no other prop's
    std::vector<glm::ivec2> shared;
};
Walls WallsUnder(const Scene& s, int x, int y);
// Walls on the empty walkable cells that the prop in (x, y) covers.
MapEdit WallGreen(const Scene& s, const MapCatalog& catalog, int x, int y);
// Empties the cell and, if asked, the prop's own walls.
MapEdit Delete(const Scene& s, const MapCatalog& catalog, int x, int y, bool withWalls);

// ---- Many things at once: a rectangle's ----

// The cells of the rectangle with corners `a` and `b` (any two opposite ones; both
// in it; cut to the map) whose props-layer cell holds an id, row by row.
std::vector<glm::ivec2> InRect(const Scene& s, glm::ivec2 a, glm::ivec2 b);
// The walls under the art of the props in `cells` and under no other prop's:
// what goes with them when they move, are deleted or are copied. One thing's are WallsUnder's own.
std::vector<glm::ivec2> OwnWalls(const Scene& s, const std::vector<glm::ivec2>& cells);
// Moves what is in `cells` by `by`, each by the rules of Move, as one edit: all of
// it or, if anything can't go, none (the message says what and why). With
// `withWalls` their own walls go too. A wall that would land on a warp's cell is
// left out, as Move leaves out its own. One cell: Move.
MapEdit MoveMany(const Scene& s, const MapCatalog& catalog, const std::vector<glm::ivec2>& cells, glm::ivec2 by,
                 bool withWalls);
// Empties `cells` and, if asked, their own walls, as one edit. One cell: Delete.
MapEdit DeleteMany(const Scene& s, const MapCatalog& catalog, const std::vector<glm::ivec2>& cells, bool withWalls);

// What Copy took: ids at cells counted from the top-left corner of the rectangle they fill.
struct Clip {
    std::vector<CellChange> cells;   // x, y from the corner, and the id
    int w = 0, h = 0;
    bool Empty() const { return cells.empty(); }
};
Clip Copy(const Scene& s, const std::vector<glm::ivec2>& cells, bool withWalls);
// Puts `clip` down with its top-left corner at `at`: each id by the rules of Place
// (an empty cell, or a wall for something solid; nothing solid on a warp), all or
// nothing; its walls go on empty cells and stay off warps. An NPC put down again is
// the same person in one more place, which the message says.
MapEdit Stamp(const Scene& s, const MapCatalog& catalog, const Clip& clip, glm::ivec2 at);
}  // namespace MapEditor
