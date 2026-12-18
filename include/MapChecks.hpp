#pragma once
// Checks of how maps are joined: every warp in connections.txt. The map
// preview, the viewer and --check all use these, so they say the same.
#include "ContentTools.hpp"
#include "MapPreview.hpp"

#include <map>
#include <string>
#include <vector>

namespace MapChecks {

// The maps on disk, each read once and only when asked for.
class MapSet {
public:
    explicit MapSet(const MapCatalog& catalog);
    bool Exists(const std::string& map) const;
    const MapPreview::MapLayers& Get(const std::string& map);   // only for a map that exists
    const std::vector<std::string>& Names() const { return m_Names; }
    const MapCatalog& Catalog() const { return m_Catalog; }

private:
    const MapCatalog& m_Catalog;
    std::vector<std::string> m_Names;
    std::map<std::string, MapPreview::MapLayers> m_Maps;
};

// Something about one warp. Each mistake is one finding, however many rules it breaks.
struct WarpFinding {
    bool error = true;
    bool atSource = true;   // the end it is about
    std::string text;       // "T 0 0 -> X 1 1: T 0 0 has no door (990) next to it, ..."
};
// Why `warp` can't work; empty if it can. Cells of a map whose layers are
// broken aren't judged: that map's own errors come first.
std::vector<WarpFinding> WarpErrors(const ContentTools::Warp& warp, MapSet& maps);

// The finding as a message at its line of connections.txt. Seen from `map`,
// which the warp starts or lands on, it has a cell of that map to go to.
Diagnostic AtWarp(const WarpFinding& finding, const ContentTools::Warp& warp, const std::string& map, MapSet& maps);

// Out of a generated map the game sends the player back where they came in
// (App::HandleOverworldWarping), so that landing in connections.txt is never used.
bool LandingUnused(const ContentTools::Warp& warp);
bool IsGenerated(const std::string& map);

}  // namespace MapChecks
