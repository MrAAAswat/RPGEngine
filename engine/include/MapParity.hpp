#pragma once
// Compares what the running game placed on a map with what the map preview
// says (play-script command check_map). Pure, so it is tested without a window.
#include "MapPreview.hpp"

#include <functional>
#include <string>
#include <vector>

// Something the game placed, with the camera's movement taken out.
struct PlacedObject {
    EntryKind kind = EntryKind::PROP;
    int id = 0;
    int x = 0, y = 0;          // its cell
    float cx = 0, cy = 0;      // where its centre was put, as in WorldRect
    float w = 0, h = 0;        // its size in world units
    float z = 0;               // the depth it is drawn with now; NaN if it isn't drawn now
    float footY = 0, worldX = 0;   // where it is on the screen now: a dynamic depth depends on it
};

namespace MapParity {
// Every difference, as "MAP: prop 7 at 1,0: the game draws it at ..., the preview at ...".
// `walkable(x, y)`: can the player go there in the game now? `sometimes(x, y)`:
// is there something that isn't always there (an NPC with visibleIf, one that
// moves, a car)?
std::vector<std::string> Differences(const Scene& scene, const std::vector<PlacedObject>& placed,
                                     const std::function<bool(int, int)>& walkable,
                                     const std::function<bool(int, int)>& sometimes);
}  // namespace MapParity
