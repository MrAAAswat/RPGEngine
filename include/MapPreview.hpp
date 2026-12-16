#pragma once
// A map as the game would draw it, without a window: MapPreview::Build reads a
// map's two CSV layers and turns them into sprites (placed and ordered as the
// game does), overlay markers and diagnostics that point at the exact CSV cell
// or JSON entry. Rendering it to an image comes later (Render).
#include "ContentTools.hpp"
#include "DepthOrder.hpp"
#include "MapCatalog.hpp"
#include "PngIO.hpp"

#include <map>
#include <string>
#include <vector>

// "path:line:col: error|warning: text", as compilers print it, so editors can jump there.
struct Diagnostic {
    std::string file;   // absolute
    int line = 1, col = 1;
    bool error = true;
    std::string text;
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
    std::vector<Sprite> sprites;           // tiles first, then the props layer, row by row
    std::vector<std::string> spriteImage;  // the image each sprite shows, parallel to sprites
    std::vector<Marker> markers;
    std::vector<Diagnostic> diagnostics;
    std::map<int, int> idCounts;           // props-layer id -> how many times it is placed
};

namespace MapPreview {
// Reads <catalog.root>/maps/<mapName>_{ground,props}.csv. Never throws: a
// missing file or a bad cell is a diagnostic and the rest is still built.
Scene Build(const std::string& mapName, const MapCatalog& catalog, ImageSource& images,
            const std::vector<ContentTools::Warp>& warps);
}  // namespace MapPreview
