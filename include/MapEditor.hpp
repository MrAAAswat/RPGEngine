#pragma once
// The rules of the map editor (docs/superpowers/specs/2026-12-19-map-editor-design.md):
// what a click does to the props layer. Pure functions from a Scene to the
// cells to change and a message; MapDocument writes them.
#include "MapCatalog.hpp"
#include "MapDocument.hpp"
#include "MapPreview.hpp"

#include <string>
#include <vector>

struct MapEdit {
    std::vector<CellChange> cells;   // none: refused, or nothing to do
    std::string message;             // what is done, or why not
    bool ground = false;             // the cells are of the ground layer, not the props layer
    Margins grow{};                  // first make both layers this much bigger; `cells` are counted after it
};

namespace MapEditor {
// The props that can be placed and match `search` (part of the id, the name or
// the image's file name, in any case), by id. Invisible walls have their own tool.
std::vector<const CatalogEntry*> Placeable(const MapCatalog& catalog, const std::string& search);
// "308 LabTable"
std::string Name(const MapCatalog& catalog, int id);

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

// Puts prop `id` in a cell that is empty or, if the prop is solid, holds a wall.
MapEdit Place(const Scene& s, const MapCatalog& catalog, int id, int x, int y);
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
}  // namespace MapEditor
