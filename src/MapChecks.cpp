#include "MapChecks.hpp"

#include "GameConfig.hpp"

#include <algorithm>
#include <filesystem>
#include <utility>

namespace MapChecks {
namespace {

using ContentTools::Warp;

constexpr std::pair<int, int> NEIGHBOURS[] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}};

std::string Cell(int x, int y) { return std::to_string(x) + " " + std::to_string(y); }

std::string Name(const Warp& w) {   // as connections.txt writes it
    return w.from + " " + Cell(w.fx, w.fy) + " -> " + w.to + " " + Cell(w.tx, w.ty) + ": ";
}

// Why the player can't stand on a cell; "" if they can.
std::string WhySolid(const MapPreview::MapLayers& map, int x, int y, const MapCatalog& catalog) {
    const int ground = MapGrid::CellAt(map.ground.cells, x, y, -1), prop = MapGrid::CellAt(map.props.cells, x, y, -1);
    if (!catalog.StaticSolid(ground, prop)) return "";
    const CatalogEntry* tile = catalog.Find(ground, true);
    if (ground == -1) return "no ground tile";
    if (!tile) return "unknown ground tile " + std::to_string(ground);
    if (!tile->walkable) return "ground tile " + std::to_string(ground) + " " + tile->label;
    const CatalogEntry* e = catalog.Find(prop, false);
    return (e->kind == EntryKind::ITEM ? "item " : "prop ") + std::to_string(prop) + " " + e->label;
}

int PropAt(const MapPreview::MapLayers& map, int x, int y) { return MapGrid::CellAt(map.props.cells, x, y, -1); }

// "no such map" or "outside it"; "" if the cell is there.
std::string WhyNowhere(const std::string& map, int x, int y, MapSet& maps) {
    if (!maps.Exists(map)) {
        const std::string closest = ContentTools::ClosestName(map, maps.Names());
        return "there is no map \"" + map + "\"" + (closest.empty() ? "" : "; did you mean \"" + closest + "\"?");
    }
    const auto& layers = maps.Get(map);
    if (!layers.sound) return "";
    const int w = static_cast<int>(layers.ground.cells[0].size()), h = static_cast<int>(layers.ground.cells.size());
    if (x >= 0 && y >= 0 && x < w && y < h) return "";
    return Cell(x, y) + " is outside " + map + ", which is " + std::to_string(w) + "x" + std::to_string(h) + " cells (x 0-" +
           std::to_string(w - 1) + ", y 0-" + std::to_string(h - 1) + ")";
}

// The player stands on the source cell and bumps into a 990 next to it (Player.cpp:111).
std::string WhyNeverTriggers(const Warp& w, MapSet& maps) {
    const auto& map = maps.Get(w.from);
    const MapCatalog& catalog = maps.Catalog();
    const std::string here = w.from + " " + Cell(w.fx, w.fy);
    if (PropAt(map, w.fx, w.fy) == GameConfig::PROP_INVISIBLE_DOOR) {
        std::vector<std::string> stand;
        for (const auto& [dx, dy] : NEIGHBOURS)
            if (WhySolid(map, w.fx + dx, w.fy + dy, catalog).empty()) stand.push_back(Cell(w.fx + dx, w.fy + dy));
        std::string text = here + " is the door (990) itself; use the walkable cell in front of it, where the player stands";
        for (size_t i = 0; i < stand.size(); ++i)
            text += (i == 0 ? ": " : i + 1 == stand.size() ? " or " : ", ") + stand[i];
        return text;
    }
    if (const std::string why = WhySolid(map, w.fx, w.fy, catalog); !why.empty())
        return here + " is not walkable (" + why + "), so the warp can never trigger";
    for (const auto& [dx, dy] : NEIGHBOURS)
        if (PropAt(map, w.fx + dx, w.fy + dy) == GameConfig::PROP_INVISIBLE_DOOR) return "";
    return here + " has no door (990) next to it, so the warp can never trigger";
}

}  // namespace

bool IsGenerated(const std::string& map) { return map.rfind("GENERATED_", 0) == 0; }
bool LandingUnused(const Warp& warp) { return IsGenerated(warp.from); }

MapSet::MapSet(const MapCatalog& catalog) : m_Catalog(catalog), m_Names(ContentTools::MapNames(catalog.root)) {}

bool MapSet::Exists(const std::string& map) const { return std::binary_search(m_Names.begin(), m_Names.end(), map); }

const MapPreview::MapLayers& MapSet::Get(const std::string& map) {
    const auto it = m_Maps.find(map);
    return it != m_Maps.end() ? it->second : m_Maps.emplace(map, MapPreview::ReadLayers(map, m_Catalog)).first->second;
}

std::vector<WarpFinding> WarpErrors(const Warp& w, MapSet& maps) {
    std::vector<WarpFinding> found;
    auto add = [&](bool atSource, const std::string& problem) {
        if (!problem.empty()) found.push_back({true, atSource, Name(w) + problem});
        return !problem.empty();
    };
    auto judged = [&](const std::string& map) { return maps.Exists(map) && maps.Get(map).sound; };
    if (!IsGenerated(w.from) && !add(true, WhyNowhere(w.from, w.fx, w.fy, maps)) && judged(w.from))
        add(true, WhyNeverTriggers(w, maps));
    if (!IsGenerated(w.to) && !add(false, WhyNowhere(w.to, w.tx, w.ty, maps)) && judged(w.to) && !LandingUnused(w) &&
        // Landing on a door (990) is how warps into buildings work: the player steps off it.
        PropAt(maps.Get(w.to), w.tx, w.ty) != GameConfig::PROP_INVISIBLE_DOOR) {
        const std::string why = WhySolid(maps.Get(w.to), w.tx, w.ty, maps.Catalog());
        if (!why.empty()) add(false, "it lands on a cell that is not walkable (" + why + ")");
    }
    return found;
}

Diagnostic AtWarp(const WarpFinding& finding, const Warp& w, const std::string& map, MapSet& maps) {
    Diagnostic d{maps.Catalog().root + "/maps/connections.txt", w.line, finding.atSource ? w.fromCol : w.toCol,
                 finding.error, finding.text};
    const bool source = w.from == map && (finding.atSource || w.to != map);
    if ((!source && w.to != map) || !maps.Exists(map)) return d;
    // A point outside the map: the nearest cell it has.
    const MapLayer& ground = maps.Get(map).ground.cells;
    if (ground.empty() || ground[0].empty()) return d;
    d.y = std::clamp(source ? w.fy : w.ty, 0, static_cast<int>(ground.size()) - 1);
    d.x = std::clamp(source ? w.fx : w.tx, 0, static_cast<int>(ground[0].size()) - 1);
    return d;
}

}  // namespace MapChecks
