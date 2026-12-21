#pragma once
// The rules of the editor's Warp tool: which door and which cell in front of it
// a click means, and the lines of connections.txt that join two maps. Pure
// functions; MapViewerModel writes the files.
#include "ContentTools.hpp"
#include "MapPreview.hpp"

#include <string>
#include <vector>

// One end of a warp. The player stands on `stand` and bumps into `door` (990).
struct WarpEnd {
    std::string map;
    glm::ivec2 stand{-1, -1};
    glm::ivec2 door{-1, -1};   // (-1, -1): only a landing
    bool newDoor = false;      // `door` still has to be written into the props layer
    std::string problem{};     // why it can't be one; "" if it can
};

namespace WarpEditor {
// A door means the cell in front of it, the cell in front of a door means that
// door, and an empty cell or a wall gets a new door.
WarpEnd EndAt(const std::string& map, const MapPreview::MapLayers& layers, const MapCatalog& catalog,
              const std::vector<ContentTools::Warp>& warps, glm::ivec2 cell);
// Where a one-way warp puts the player.
WarpEnd LandingAt(const std::string& map, const MapPreview::MapLayers& layers, const MapCatalog& catalog, glm::ivec2 cell);

// connections.txt with the warp added at the end, and its way back.
std::string Add(const std::string& text, const WarpEnd& from, const WarpEnd& to, bool back);
// Without the warp and, if there is one, the warp that exactly goes back. False
// if the line no longer holds that warp.
bool Remove(const std::string& text, const ContentTools::Warp& warp, std::string& out);
}  // namespace WarpEditor
