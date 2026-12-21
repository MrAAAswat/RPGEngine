#include "WarpEditor.hpp"

#include "GameConfig.hpp"

#include <sstream>

namespace WarpEditor {
namespace {

using ContentTools::Warp;

// In front of a door seen from above is below it.
const glm::ivec2 AROUND[] = {{0, 1}, {0, -1}, {-1, 0}, {1, 0}};

int PropAt(const MapPreview::MapLayers& layers, glm::ivec2 c) { return MapGrid::CellAt(layers.props.cells, c.x, c.y, -1); }

bool OnMap(const MapPreview::MapLayers& layers, glm::ivec2 c) {
    const MapLayer& ground = layers.ground.cells;
    return c.x >= 0 && c.y >= 0 && c.y < static_cast<int>(ground.size()) && c.x < static_cast<int>(ground[c.y].size());
}

bool CanStand(const MapPreview::MapLayers& layers, const MapCatalog& catalog, glm::ivec2 c) {
    return OnMap(layers, c) && !catalog.StaticSolid(MapGrid::CellAt(layers.ground.cells, c.x, c.y, -1), PropAt(layers, c));
}

std::string Line(const WarpEnd& from, const WarpEnd& to) {
    std::ostringstream out;
    out << from.map << ' ' << from.stand.x << ' ' << from.stand.y << " -> " << to.map << ' ' << to.stand.x << ' ' << to.stand.y;
    return out.str();
}

}  // namespace

WarpEnd EndAt(const std::string& map, const MapPreview::MapLayers& layers, const MapCatalog& catalog,
              const std::vector<Warp>& warps, glm::ivec2 cell) {
    WarpEnd end;
    end.map = map;
    if (!OnMap(layers, cell)) {
        end.problem = "that is outside the map";
        return end;
    }
    const int there = PropAt(layers, cell);
    const bool door = there == GameConfig::PROP_INVISIBLE_DOOR;
    if (!door && CanStand(layers, catalog, cell))
        for (const auto& step : AROUND)
            if (end.door.x < 0 && PropAt(layers, cell + step) == GameConfig::PROP_INVISIBLE_DOOR) {
                end.stand = cell;
                end.door = cell + step;
            }
    if (end.door.x < 0) {
        if (!door && there > 0 && there != GameConfig::PROP_INVISIBLE_WALL) {
            const CatalogEntry* e = catalog.Find(there, false);
            end.problem = "the cell holds " + std::to_string(there) + (e ? " " + e->label : "") + "; choose a wall or an empty cell for the door";
            return end;
        }
        end.door = cell;
        end.newDoor = !door;
        for (const auto& step : AROUND)
            if (end.stand.x < 0 && CanStand(layers, catalog, cell + step)) end.stand = cell + step;
        if (end.stand.x < 0) {
            end.problem = "there is no cell next to that door where the player can stand";
            return end;
        }
    }
    for (const auto& w : warps)
        if (w.from == map && w.fx == end.stand.x && w.fy == end.stand.y)
            end.problem = "a warp to " + w.to + " already starts at " + std::to_string(w.fx) + "," + std::to_string(w.fy) + "; remove that one first";
    return end;
}

WarpEnd LandingAt(const std::string& map, const MapPreview::MapLayers& layers, const MapCatalog& catalog, glm::ivec2 cell) {
    WarpEnd end;
    end.map = map;
    end.stand = cell;
    if (!OnMap(layers, cell)) end.problem = "that is outside the map";
    else if (!CanStand(layers, catalog, cell)) end.problem = "the player can't stand there";
    return end;
}

std::string Add(const std::string& text, const WarpEnd& from, const WarpEnd& to, bool back) {
    const std::string newline = text.find("\r\n") != std::string::npos ? "\r\n" : "\n";
    std::string out = text;
    if (!out.empty() && out.back() != '\n') out += newline;
    out += Line(from, to) + newline;
    if (back) out += Line(to, from) + newline;
    return out;
}

bool Remove(const std::string& text, const Warp& warp, std::string& out) {
    out.clear();
    bool found = false;
    int n = 0;
    for (size_t start = 0; start < text.size();) {
        const size_t newline = text.find('\n', start);
        const size_t end = newline == std::string::npos ? text.size() : newline + 1;
        const std::string line = text.substr(start, end - start);
        start = end;
        ++n;
        std::istringstream in(line.substr(0, line.find("//")));
        Warp w{};
        std::string arrow;
        const bool warpLine = static_cast<bool>(in >> w.from >> w.fx >> w.fy >> arrow >> w.to >> w.tx >> w.ty) && arrow == "->";
        auto is = [&](const std::string& from, int fx, int fy, const std::string& to, int tx, int ty) {
            return warpLine && w.from == from && w.fx == fx && w.fy == fy && w.to == to && w.tx == tx && w.ty == ty;
        };
        if (n == warp.line && is(warp.from, warp.fx, warp.fy, warp.to, warp.tx, warp.ty)) found = true;
        else if (!is(warp.to, warp.tx, warp.ty, warp.from, warp.fx, warp.fy)) out += line;
    }
    return found;
}

}  // namespace WarpEditor
