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
#include "Sight.hpp"
#include "Zones.hpp"

#include <glm/vec2.hpp>

#include <map>
#include <optional>
#include <set>
#include <functional>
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
        WARP_TO,          // a warp lands here; text = "MAP X,Y" it comes from
        NPC_STANDS,       // an NPC that is always there and stays on its cell; text = its id
        NPC_SOMETIMES,    // an NPC that can be away from its cell: hidden, walking around or walking up; text = its id
        NPC_MOVES,        // an NPC that wanders or patrols
        NPC_COND,         // an NPC shown only when its visibleIf holds
        NPC_HIDDEN,       // an NPC with "visible": false (not drawn)
        SIGHT,            // an NPC's line of sight; text = "<direction> <cells seen>"
        UNKNOWN_ID,       // text = the id
        SOLID             // the game's static IsWalkable says no
    } kind;
    int x = 0, y = 0;
    std::string text;
    bool bad = false;     // a warp end with a problem
};

// A prop's light (props.json "light", phase 41), where the game has it when the map has just
// loaded: the camera at its start, flicker at moment 0.
struct SceneLight {
    int id = 0, x = 0, y = 0;   // the prop and its cell
    LitPoint point;
};

struct Scene {
    std::string map;
    int w = 0, h = 0;                      // cells
    bool readable = true;                  // false if a CSV is missing or has a cell that isn't a number
    MapLayer ground, props;                // the ids as read (a broken cell is -1)
    std::vector<Sprite> sprites;           // tiles first, then the props layer, row by row
    std::vector<std::string> spriteImage;  // the image each sprite shows, parallel to sprites
    std::vector<Marker> markers;
    std::vector<Zone> zones;               // of this map, as in zones.json
    std::vector<Diagnostic> diagnostics;
    std::map<int, int> idCounts;           // props-layer id -> how many times it is placed
    std::map<int, std::vector<glm::ivec2>> covers;   // props-layer id -> the cells its visible art covers, from the cell it is in
    std::vector<size_t> order;             // sprites, back to front
    std::vector<char> blocked;             // w * h: 1 where the player can't go (solid, or an NPC that always stands there)
    std::set<std::string> neighbours;      // the maps its checks read, such as those its warps join it to (they may not exist)
    std::vector<std::string> images;       // every image file the build looked at (also ones not there), sorted
    std::optional<Ambient> lighting;       // display.json's "lighting" for this map; none: it isn't lit
    std::vector<SceneLight> lights;        // its props' lights, drawn only when it is lit
};

struct RenderOptions {
    int scale = 1;        // image pixels per art pixel: a cell is 16 * scale pixels (4 = the game's screen size)
    bool plain = false;   // art only: no overlays, no gutter, no legend
    bool grade = true;    // draw the art through display.json's colour grade
    bool grid = true, walls = true, warps = true, legend = true;
    glm::ivec2 camera{-1, -1};   // outline what the screen shows with the player at this cell; -1 = don't
};
inline bool operator==(const RenderOptions& a, const RenderOptions& b) {
    return a.scale == b.scale && a.plain == b.plain && a.grade == b.grade && a.grid == b.grid && a.walls == b.walls &&
           a.warps == b.warps && a.legend == b.legend && a.camera == b.camera;
}
inline bool operator!=(const RenderOptions& a, const RenderOptions& b) { return !(a == b); }

// The cells a prop's art covers (judged by its visible pixels), and which of
// them the player can walk on.
struct Footprint {
    int id = 0;   // 0: none
    glm::ivec2 placed{-1, -1};
    std::vector<glm::ivec2> cells, walkable;   // inside the map, row by row
};

namespace MapChecks {
class MapSet;
}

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
    bool sound = true;                  // readable, and both are the same rectangle (unknown ids are allowed)
};
// Reads and checks a map's two layers. The preview, the viewer and --check all
// use this, so they report the same problems.
MapLayers ReadLayers(const std::string& map, const MapCatalog& catalog);
// A message about a cell, at its place in the CSV.
Diagnostic CellDiagnostic(const LayerFile& layer, int x, int y, bool error, const std::string& text);
// "T (x 1, y 0) = line 1, field 2"
std::string Where(const std::string& map, int x, int y);

// Whether conditions hold at a moment of the story (StoryState::Test).
using StoryHolds = std::function<bool(const nlohmann::json& conditions)>;

// Reads <catalog.root>/maps/<mapName>_{ground,props}.csv. Never throws: a
// missing file or a bad cell is a diagnostic and the rest is still built.
// With `holds`, NPCs are drawn as they are at that moment: not at all if their
// visibleIf doesn't hold, and in the first look whose "if" holds. Without it,
// every NPC is drawn as its "texture". `maps` (made with the same catalog) is
// where the other maps and the data files the checks need are read from; without
// it, Build reads them itself.
Scene Build(const std::string& mapName, const MapCatalog& catalog, ImageSource& images,
            const std::vector<ContentTools::Warp>& warps, const StoryHolds& holds = {}, MapChecks::MapSet* maps = nullptr);

// "prop 8 (Tower.png): 400 world units ..." if a sprite this size pops in at the screen edge, else "".
std::string TallPropWarning(const CatalogEntry& e, const WorldRect& rect);

// The cells the visible pixels of `e` cover when its id is in cell (0, 0); itself if it has no image.
std::vector<glm::ivec2> CoveredCells(const CatalogEntry& e, ImageSource& images);
// The cells a SIGHT marker sees, nearest first.
std::vector<Sight::Cell> SightCells(const Marker& m);
// The image the game draws for `e` (an NPC's for the way it faces); "" if it draws none.
std::string ImageOf(const CatalogEntry& e, ImageSource& images);
// The sprites of the props layer that are in cell (x, y) or whose art covers it, front first (indexes into s.sprites).
std::vector<size_t> ArtAt(const Scene& s, int x, int y);
Footprint FootprintOf(const Scene& s, size_t sprite);

// ---- Drawing ----

// The map with the game's placement and draw order, then the overlays:
// coordinates, solid cells, invisible props, warps, NPC marks, unknown ids and
// a legend. An image the game can't draw is a magenta box, even with `plain`.
Rgba Render(const Scene& s, const MapCatalog& c, ImageSource& images, const ColorGrade& g, const RenderOptions& o);
// The top-left pixel of cell (x, y) in the image Render makes with the same options.
glm::ivec2 CellToPixel(const Scene& s, const RenderOptions& o, int x, int y);

struct PixelRect {
    int x = 0, y = 0, w = 0, h = 0;
};

// The part of the picture that Render draws differently for `after` than for
// `before` with the same options and the same images and grade: the pixels of
// everything drawn for one and not for the other. Empty (w = 0) if nothing
// changed; nothing at all if the whole picture has to be drawn again: the map's
// size or the canvas changed, the legend or the camera is drawn, or the change
// is too big to be worth it. (Everything Render draws lands in the same pixels
// wherever it is drawn from, which is what makes a part come out exact.)
std::optional<PixelRect> ChangedPart(const Scene& before, const Scene& after, const RenderOptions& o);
// Draws `part` of Render(s, ...) over the same pixels of `picture`, which is
// Render's picture of a scene whose ChangedPart from `s` is `part`; afterwards
// `picture` is the same as Render(s, ...) would make.
void RenderPart(Rgba& picture, const PixelRect& part, const Scene& s, ImageSource& images, const ColorGrade& g,
                const RenderOptions& o);
// What the game's window shows when the player stands in cell (x, y), in the
// pixels of the image Render makes; it may reach outside it. The camera always
// has the player in the middle, also at the edge of a map (Map::WarpTo).
PixelRect CameraView(const Scene& s, const RenderOptions& o, int x, int y);
// "x 0-15, y 3-9": the cells of the map that are then wholly on the screen.
std::string CameraCells(const Scene& s, int x, int y);

// The label of a warp that starts on the map, placed clear of the other labels, the warps and the doors.
struct WarpLabel {
    std::string text;   // "> MAP X,Y"
    bool bad = false;
    int x = 0, y = 0;   // the warp's cell
    PixelRect rect;     // in the image Render makes
};
std::vector<WarpLabel> WarpLabels(const Scene& s, const RenderOptions& o);

// An entry's picture as the legend shows it, made to fit in size x size pixels.
Rgba Thumbnail(const CatalogEntry& e, int size, ImageSource& images, const ColorGrade& g, const RenderOptions& o);

struct LegendRow {
    const CatalogEntry* entry;
    int count;
};
// The ids the map uses: ground tiles, then the props layer, each by id.
std::vector<LegendRow> LegendRows(const Scene& s, const MapCatalog& c);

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
