#pragma once
// A map as the game would draw it, without a window: MapPreview::Build reads a
// map's two CSV layers and turns them into sprites (placed and ordered as the
// game does), overlay markers and diagnostics that point at the exact CSV cell
// or JSON entry. Render draws that scene as an image; RenderPalette draws every
// id that can be placed. Both are in MapRender.cpp.
#include "ContentTools.hpp"
#include "DepthOrder.hpp"
#include "MapCatalog.hpp"
#include "MapGrid.hpp"
#include "PngIO.hpp"

#include <glm/vec2.hpp>

#include <map>
#include <set>
#include <string>
#include <vector>

// "path:line:col: error|warning: text", as compilers print it, so editors can jump there.
struct Diagnostic {
    std::string file;   // absolute
    int line = 1, col = 1;
    bool error = true;
    std::string text;
    int x = -1, y = -1;   // the map cell it is about; -1 if none
    // The path is relative to `cwd` when the file is inside it, otherwise absolute; always with '/'.
    std::string Format(const std::string& cwd) const;
};

struct Marker {
    enum Kind {
        WALL,             // an invisible solid prop (999)
        DOOR,             // the invisible door (990)
        OTHER_INVISIBLE,  // any other prop without an image; text = its id
        WARP_FROM,        // a warp starts here; text = "MAP X,Y" it goes to
        WARP_TO,          // a warp lands here
        NPC_COND,         // an NPC shown only when its visibleIf holds
        NPC_HIDDEN,       // an NPC with "visible": false (not drawn)
        SIGHT,            // an NPC's line of sight; text = "<direction> <range>"
        UNKNOWN_ID,       // text = the id
        SOLID             // the game's static IsWalkable says no
    } kind;
    int x = 0, y = 0;
    std::string text;
};

struct Scene {
    std::string map;
    int w = 0, h = 0;                      // cells
    bool readable = true;                  // false if a CSV is missing or has a cell that isn't a number
    MapLayer ground, props;                // the ids as read (a broken cell is -1)
    std::vector<Sprite> sprites;           // tiles first, then the props layer, row by row
    std::vector<std::string> spriteImage;  // the image each sprite shows, parallel to sprites
    std::vector<Marker> markers;
    std::vector<Diagnostic> diagnostics;
    std::map<int, int> idCounts;           // props-layer id -> how many times it is placed
};

struct RenderOptions {
    int scale = 1;        // image pixels per art pixel: a cell is 16 * scale pixels (4 = the game's screen size)
    bool plain = false;   // art only: no overlays, no gutter, no legend
    bool grade = true;    // draw the art through display.json's colour grade
    bool grid = true, walls = true, warps = true, legend = true;
};

namespace MapPreview {
// One CSV layer: its cells, and its lines (to find a cell's column).
struct LayerFile {
    std::string path;
    MapLayer cells;
    std::vector<std::string> lines;
};
struct MapLayers {
    LayerFile ground, props;
    std::vector<Diagnostic> problems;   // bad cells, rows of different lengths, unknown ids
    bool readable = true;               // both files were read and every cell is a number
};
// Reads and checks a map's two layers. The preview, the viewer and --check all
// use this, so they report the same problems.
MapLayers ReadLayers(const std::string& map, const MapCatalog& catalog);

// Reads <catalog.root>/maps/<mapName>_{ground,props}.csv. Never throws: a
// missing file or a bad cell is a diagnostic and the rest is still built.
Scene Build(const std::string& mapName, const MapCatalog& catalog, ImageSource& images,
            const std::vector<ContentTools::Warp>& warps);

// What the warps check of a map: `x, y` is the cell to look at.
struct CellProblem {
    int x, y;
    std::string text;
};
std::vector<CellProblem> WarpProblems(const std::string& map, const MapLayer& ground, const MapLayer& props,
                                      const MapCatalog& catalog, const std::vector<ContentTools::Warp>& warps);
// "prop 8 (Tower.png): 400 world units ..." if a sprite this size pops in at the screen edge, else "".
std::string TallPropWarning(const CatalogEntry& e, const WorldRect& rect);

// ---- Drawing ----

// The map with the game's placement and draw order, then the overlays:
// coordinates, solid cells, invisible props, warps, NPC marks, unknown ids and
// a legend. An image the game can't draw is a magenta box, even with `plain`.
Rgba Render(const Scene& s, const MapCatalog& c, ImageSource& images, const ColorGrade& g, const RenderOptions& o);
// The top-left pixel of cell (x, y) in the image Render makes with the same options.
glm::ivec2 CellToPixel(const Scene& s, const RenderOptions& o, int x, int y);

struct LegendRow {
    const CatalogEntry* entry;
    int count;
};
// The ids the map uses: ground tiles, then the props layer, each by id.
std::vector<LegendRow> LegendRows(const Scene& s, const MapCatalog& c);

struct PixelRect {
    int x = 0, y = 0, w = 0, h = 0;
};
struct PaletteBox {
    const CatalogEntry* entry;
    PixelRect box;               // the cells the sprite covers
    PixelRect anchor;            // the cell its id is typed into
    int cellsW = 1, cellsH = 1;
};
// Where each catalog entry is on the palette: tiles, props, NPCs, items, each by id.
std::vector<PaletteBox> PaletteLayout(const MapCatalog& c, ImageSource& images, const RenderOptions& o);
// Every entry at its size around its anchor cell. `summary` becomes "32 tiles, 96 props, 38 NPCs, 12 items".
Rgba RenderPalette(const MapCatalog& c, ImageSource& images, const ColorGrade& g, const RenderOptions& o,
                   std::string& summary);
// The unused ids from 1 up, as ranges: "3-4, 6-8, 10+".
std::string FreeIds(const std::set<int>& used);
}  // namespace MapPreview
