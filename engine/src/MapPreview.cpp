#include "MapPreview.hpp"

#include "GameConfig.hpp"
#include "MapChecks.hpp"
#include "MapGrid.hpp"
#include "ViewCull.hpp"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <set>
#include <sstream>
#include <unordered_map>

namespace fs = std::filesystem;

std::string Diagnostic::Format(const std::string& cwd) const {
    std::string path = file;
    std::replace(path.begin(), path.end(), '\\', '/');
    std::string base = cwd;
    std::replace(base.begin(), base.end(), '\\', '/');
    while (!base.empty() && base.back() == '/') base.pop_back();
    if (!base.empty() && path.size() > base.size() + 1 && path.compare(0, base.size(), base) == 0 &&
        path[base.size()] == '/')
        path = path.substr(base.size() + 1);
    std::ostringstream out;
    out << path << ':' << line << ':' << col << ": " << (error ? "error" : "warning") << ": " << text;
    return out.str();
}

namespace MapPreview {

Diagnostic CellDiagnostic(const LayerFile& layer, int x, int y, bool error, const std::string& text) {
    int col = 0;
    if (y >= 0 && y < static_cast<int>(layer.lines.size())) col = MapGrid::CellColumnInLine(layer.lines[y], x);
    return {layer.path, y + 1, std::max(col, 1), error, text, x, y};
}

std::string Where(const std::string& map, int x, int y) {
    return map + " (x " + std::to_string(x) + ", y " + std::to_string(y) + ") = line " + std::to_string(y + 1) +
           ", field " + std::to_string(x + 1);
}

namespace {

LayerFile ReadLayer(const std::string& path, std::vector<MapGrid::CsvProblem>& problems) {
    LayerFile layer;
    layer.path = path;
    std::ifstream in(fs::u8path(path), std::ios::binary);
    if (!in) {
        problems.push_back({0, 0, 0, "can't open " + path});   // as MapGrid::LoadCsvChecked says it
        return layer;
    }
    const std::string text{std::istreambuf_iterator<char>(in), {}};
    std::istringstream lines(text);
    for (std::string line; std::getline(lines, line);) layer.lines.push_back(line);
    std::istringstream cells(text);
    layer.cells = MapGrid::ParseCsvChecked(cells, problems);
    return layer;
}

// The first row whose length isn't the usual one; false if there is none.
bool OddRow(const LayerFile& layer, Diagnostic& out) {
    std::map<size_t, int> lengths;
    for (const auto& row : layer.cells) ++lengths[row.size()];
    if (lengths.size() < 2) return false;
    size_t usual = 0;
    int most = 0;
    for (const auto& [length, rows] : lengths)
        if (rows >= most) {
            usual = length;
            most = rows;
        }
    int y = 0;
    while (layer.cells[y].size() == usual) ++y;
    const size_t n = layer.cells[y].size();
    out = {layer.path, y + 1, 1, true,
           "this row has " + std::to_string(n) + (n == 1 ? " cell" : " cells") + ", the others have " + std::to_string(usual),
           0, y};
    return true;
}

// Width of a layer: its longest row.
int Width(const MapLayer& layer) {
    size_t w = 0;
    for (const auto& row : layer) w = std::max(w, row.size());
    return static_cast<int>(w);
}

const char* Noun(EntryKind kind) {
    switch (kind) {
        case EntryKind::TILE: return "tile";
        case EntryKind::NPC: return "NPC";
        case EntryKind::ITEM: return "item";
        default: return "prop";
    }
}

const char* DataFile(EntryKind kind) {
    switch (kind) {
        case EntryKind::TILE: return "tiles.json";
        case EntryKind::NPC: return "npcs.json";
        case EntryKind::ITEM: return "items.json";
        default: return "props.json";
    }
}

// "a ground tile (HouseFloor.png)", "an item (Card)"
std::string WhatItIs(const CatalogEntry& e) {
    const bool named = e.kind == EntryKind::ITEM || e.images.empty();
    const std::string name = named ? e.label : fs::u8path(e.images[0]).filename().u8string();
    const char* what = e.kind == EntryKind::TILE   ? "a ground tile ("
                       : e.kind == EntryKind::NPC  ? "an NPC ("
                       : e.kind == EntryKind::ITEM ? "an item ("
                                                   : "a prop (";
    return what + name + ")";
}

const char* ImageField(EntryKind kind) { return kind == EntryKind::PROP ? "textures[0]" : "texture"; }

// The cells where a sprite placed in cell (0, 0) with this rectangle has
// visible pixels. A rim of one pixel row or column (under a tenth of the cell)
// doesn't count: many props reach that far over, and nobody needs a wall for it.
std::vector<glm::ivec2> CoveredCells(const LoadedImage& img, const WorldRect& rect) {
    constexpr float RIM = GameConfig::EFFECTIVE_TILE_SIZE * GameConfig::EFFECTIVE_TILE_SIZE / 10;
    const Rgba box = Rgba::Blank(16, 16, 0xFFFF00FF);   // what a broken image is drawn as
    const Rgba& art = img.ok ? img.rgba : box;
    if (art.w <= 0 || art.h <= 0) return {};
    const glm::vec2 origin = MapLayout::CellCentre(0, 0);
    const float pitch = GameConfig::EFFECTIVE_TILE_SIZE, pixelW = rect.w / art.w, pixelH = rect.h / art.h;
    std::vector<int> column(art.w), row(art.h);
    for (int x = 0; x < art.w; ++x)
        column[x] = static_cast<int>(std::floor((rect.cx - rect.w / 2 + (x + 0.5f) * pixelW - origin.x) / pitch + 0.5f));
    for (int y = 0; y < art.h; ++y)
        row[y] = static_cast<int>(std::floor((origin.y - (rect.cy + rect.h / 2 - (y + 0.5f) * pixelH)) / pitch + 0.5f));
    // Visible pixels counted per cell, on a grid over the cells the image reaches.
    const auto [x0, x1] = std::minmax_element(column.begin(), column.end());
    const auto [y0, y1] = std::minmax_element(row.begin(), row.end());
    const int left = *x0, top = *y0, w = *x1 - left + 1, h = *y1 - top + 1;
    std::vector<int> pixels(static_cast<size_t>(w) * h, 0);
    for (int y = 0; y < art.h; ++y) {
        int* line = &pixels[static_cast<size_t>(row[y] - top) * w];
        const uint32_t* px = &art.px[static_cast<size_t>(y) * art.w];
        for (int x = 0; x < art.w; ++x)
            if ((px[x] >> 24) >= 32) ++line[column[x] - left];
    }
    std::vector<glm::ivec2> cells;   // row by row, as (y, x) order
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            if (const int count = pixels[static_cast<size_t>(y) * w + x];
                count > 0 && static_cast<float>(count) * pixelW * pixelH >= RIM)
                cells.push_back({left + x, top + y});
    return cells;
}

class Builder {
public:
    Builder(const std::string& map, const MapCatalog& catalog, ImageSource& images, const StoryHolds& holds)
        : m_Catalog(catalog), m_Images(images), m_Holds(holds) {
        m_Scene.map = map;
    }

    Scene Run(const std::vector<ContentTools::Warp>& warps, MapChecks::MapSet& maps) {
        MapLayers layers = ReadLayers(m_Scene.map, m_Catalog);
        maps.Put(m_Scene.map, layers);   // the checks of this map's warps read it from there
        m_Layers = &maps.Get(m_Scene.map);   // and what a person sees past
        m_Ground = std::move(layers.ground);
        m_Props = std::move(layers.props);
        m_Scene.diagnostics = std::move(layers.problems);
        m_Scene.readable = layers.readable;
        m_Scene.ground = m_Ground.cells;
        m_Scene.props = m_Props.cells;

        m_Scene.w = std::max(Width(m_Ground.cells), Width(m_Props.cells));
        m_Scene.h = static_cast<int>(std::max(m_Ground.cells.size(), m_Props.cells.size()));

        m_Scene.sprites.reserve(static_cast<size_t>(m_Scene.w) * m_Scene.h * 5 / 4);
        m_Scene.spriteImage.reserve(m_Scene.sprites.capacity());
        for (int y = 0; y < static_cast<int>(m_Ground.cells.size()); ++y)
            for (int x = 0; x < static_cast<int>(m_Ground.cells[y].size()); ++x) AddGround(x, y);
        for (int y = 0; y < static_cast<int>(m_Props.cells.size()); ++y)
            for (int x = 0; x < static_cast<int>(m_Props.cells[y].size()); ++x) AddProp(x, y);
        m_Solid.assign(static_cast<size_t>(m_Scene.w) * m_Scene.h, 0);
        for (int y = 0; y < m_Scene.h; ++y)
            for (int x = 0; x < m_Scene.w; ++x)
                if (m_Catalog.StaticSolid(Ground(x, y), Prop(x, y))) {
                    m_Solid[static_cast<size_t>(y) * m_Scene.w + x] = 1;
                    m_Scene.markers.push_back({Marker::SOLID, x, y, ""});
                }

        CheckWarps(warps, maps);
        std::vector<std::string> lightingErrors;   // --check reports them
        m_Scene.lighting = Lighting::FromDisplay(maps.Data("display.json"), lightingErrors).For(m_Scene.map);
        for (auto& sprite : m_Scene.sprites) sprite.order = &sprite - m_Scene.sprites.data();
        m_Scene.order = DepthOrder::MapOrder(m_Scene.sprites);
        FindBlocked();
        for (const auto& w : DepthOrder::CheckPairs(m_Scene.sprites)) {
            const Sprite& a = m_Scene.sprites[w.a];
            AtCell(a.kind == EntryKind::TILE ? m_Ground : m_Props, a.x, a.y, false, w.text);
        }
        for (const auto& [path, image] : m_Loaded) m_Scene.images.push_back(path);
        std::sort(m_Scene.images.begin(), m_Scene.images.end());
        return std::move(m_Scene);
    }

private:
    int Ground(int x, int y) const { return MapGrid::CellAt(m_Ground.cells, x, y, -1); }
    int Prop(int x, int y) const { return MapGrid::CellAt(m_Props.cells, x, y, -1); }

    void AtCell(const LayerFile& layer, int x, int y, bool error, const std::string& text) {
        m_Scene.diagnostics.push_back(CellDiagnostic(layer, x, y, error, text));
    }

    void AtEntry(const CatalogEntry& e, bool error, const std::string& text) {
        m_Scene.diagnostics.push_back({e.file, e.line, e.col, error, text});
    }

    // Each image is asked for once per build: every Load asks the disk for the file's time.
    const LoadedImage& Image(const std::string& path) {
        auto it = m_Loaded.find(path);
        if (it == m_Loaded.end()) it = m_Loaded.emplace(path, &m_Images.Load(path)).first;
        return *it->second;
    }

    // The image's size, reporting it once if it can't be loaded or drawn by the game.
    std::pair<int, int> ImageSize(const std::string& path, const CatalogEntry& e) {
        if (const auto known = m_Sizes.find(path); known != m_Sizes.end()) return known->second;
        const LoadedImage& img = Image(path);
        if (!img.problem.empty() && m_ReportedImages.insert(path).second) {
            std::ostringstream text;
            text << img.problem << "; used by " << DataFile(e.kind) << ' ' << Noun(e.kind) << ' ' << e.id << ' '
                 << ImageField(e.kind);
            m_Scene.diagnostics.push_back({path, 1, 1, true, text.str()});
        }
        return m_Sizes[path] = img.ok ? std::pair{img.rgba.w, img.rgba.h} : std::pair{16, 16};
    }

    void FindBlocked() {
        m_Scene.blocked.assign(static_cast<size_t>(m_Scene.w) * m_Scene.h, 0);
        for (int y = 0; y < m_Scene.h; ++y)
            for (int x = 0; x < m_Scene.w; ++x) {
                const size_t at = static_cast<size_t>(y) * m_Scene.w + x;
                if (m_Solid[at]) {
                    m_Scene.blocked[at] = 1;
                    continue;
                }
                const CatalogEntry* e = m_Catalog.Find(Prop(x, y), false);
                m_Scene.blocked[at] = e && MapCatalog::AlwaysBlocks(*e);
            }
    }

    void AddSprite(const CatalogEntry& e, int x, int y, const std::string& image, bool dynamicZ) {
        const auto [w, h] = ImageSize(image, e);
        Sprite s;
        s.id = e.id;
        s.kind = e.kind;
        s.x = x;
        s.y = y;
        s.rect = MapLayout::Place(e, x, y, w, h);
        s.baseZ = e.baseZ;
        s.dynamicZ = dynamicZ;
        s.imageH = static_cast<float>(h);
        if (e.kind != EntryKind::TILE && !m_Scene.covers.count(e.id))
            m_Scene.covers[e.id] = CoveredCells(Image(image), MapLayout::Place(e, 0, 0, w, h));
        m_Scene.sprites.push_back(s);
        m_Scene.spriteImage.push_back(image);
    }

    void Unknown(int id, int x, int y) {   // ReadLayers reported it
        m_Scene.markers.push_back({Marker::UNKNOWN_ID, x, y, std::to_string(id)});
    }

    void AddGround(int x, int y) {
        const int id = Ground(x, y);
        if (id == -1) return;   // no tile here
        const CatalogEntry* e = m_Catalog.Find(id, true);
        if (!e) return Unknown(id, x, y);
        if (!e->images.empty()) AddSprite(*e, x, y, e->images[0], false);
    }

    void AddProp(int x, int y) {
        const int id = Prop(x, y);
        if (id <= 0) return;   // Map.cpp skips these
        const CatalogEntry* e = m_Catalog.Find(id, false);
        if (!e) return Unknown(id, x, y);
        ++m_Scene.idCounts[id];
        switch (e->kind) {
            case EntryKind::NPC: return AddNpc(*e, x, y);
            case EntryKind::ITEM:
                if (!e->images.empty()) AddSprite(*e, x, y, e->images[0], false);
                return;
            default: break;
        }
        if (e->light) {   // where Map puts it: the middle of the prop's picture, whatever its size
            const WorldRect r = MapLayout::Place(*e, x, y, 0, 0);
            m_Scene.lights.push_back({id, x, y, LightMaths::Place(*e->light, {r.cx, r.cy}, 0.0f, LightMaths::SeedOf(x, y))});
        }
        if (e->images.empty()) {
            if (id == GameConfig::PROP_INVISIBLE_DOOR) m_Scene.markers.push_back({Marker::DOOR, x, y, ""});
            else if (!e->walkable) m_Scene.markers.push_back({Marker::WALL, x, y, ""});
            else m_Scene.markers.push_back({Marker::OTHER_INVISIBLE, x, y, std::to_string(id)});
            return;
        }
        AddSprite(*e, x, y, e->images[0], e->dynamicZ);
        CheckCulling(*e, m_Scene.sprites.back());
    }

    void AddNpc(const CatalogEntry& e, int x, int y) {
        // "visible": false only hides it: it still blocks and can be talked to (NPC::IsActive).
        m_Scene.markers.push_back(
            {MapCatalog::AlwaysBlocks(e) ? Marker::NPC_STANDS : Marker::NPC_SOMETIMES, x, y, std::to_string(e.id)});
        if (e.moves) m_Scene.markers.push_back({Marker::NPC_MOVES, x, y, ""});
        if (!e.npcVisible) {
            m_Scene.markers.push_back({Marker::NPC_HIDDEN, x, y, std::to_string(e.id)});
            return;   // NPC::LoadSprites loads nothing for these
        }
        if (!e.visibleIf.is_null()) m_Scene.markers.push_back({Marker::NPC_COND, x, y, ""});
        if (m_Holds && !e.visibleIf.is_null() && !m_Holds(e.visibleIf)) return;   // not there at this moment
        if (e.sightRange > 0) {
            const size_t seen = MapChecks::SightOf(*m_Layers, x, y, e, m_Catalog).size();
            m_Scene.markers.push_back({Marker::SIGHT, x, y, e.sightDirection + " " + std::to_string(seen)});
        }
        std::string base = e.images.empty() ? "" : e.images[0];
        if (m_Holds)   // as Map::Look: the first look whose "if" holds
            for (size_t i = 0; i < e.lookIf.size() && i + 1 < e.images.size(); ++i)
                if (m_Holds(e.lookIf[i])) {
                    base = e.images[i + 1];
                    break;
                }
        const std::string sprite =
            MapCatalog::NpcSprite(base, e.facing, [&](const std::string& p) { return !Image(p).missing; });
        const std::string texture = fs::u8path(base).filename().u8string();
        if (sprite.empty()) {
            AtEntry(e, true, "NPC " + std::to_string(e.id) + ": no sprite for texture \"" + texture +
                                 "\" and no Grant sprite either");
            return;
        }
        if (sprite.compare(0, base.size() + 1, base + "_") != 0 && m_ReportedNpcs.insert(e.id).second)
            AtEntry(e, true, "NPC " + std::to_string(e.id) + ": no sprite for texture \"" + texture +
                                 "\" (the game draws Grant)");
        AddSprite(e, x, y, sprite, e.dynamicZ);
    }

    // Props and vehicles are culled by their centre (ViewCull::MARGIN_PROPS), so a sprite
    // reaching further than the margin pops in at the screen edge.
    void CheckCulling(const CatalogEntry& e, const Sprite& s) {
        const std::string warning = TallPropWarning(e, s.rect);
        if (!warning.empty() && m_ReportedTall.insert(e.id).second) AtCell(m_Props, s.x, s.y, false, warning);
    }

    void CheckWarps(const std::vector<ContentTools::Warp>& warps, MapChecks::MapSet& maps) {
        for (const auto& w : warps) {
            const bool from = w.from == m_Scene.map, to = w.to == m_Scene.map;
            // A misspelling of this map's name is this map's problem too.
            auto meant = [&](const std::string& name) {
                return !maps.Exists(name) && ContentTools::ClosestName(name, maps.Names()) == m_Scene.map;
            };
            if (!from && !to && !meant(w.from) && !meant(w.to)) continue;
            for (const auto& name : {w.from, w.to})
                if (name != m_Scene.map && !MapChecks::IsGenerated(name)) m_Scene.neighbours.insert(name);
            const auto errors = MapChecks::WarpErrors(w, maps);
            for (const auto& e : errors) m_Scene.diagnostics.push_back(MapChecks::AtWarp(e, w, m_Scene.map, maps));
            const std::string source = w.from + " " + std::to_string(w.fx) + "," + std::to_string(w.fy);
            const std::string landing = w.to + " " + std::to_string(w.tx) + "," + std::to_string(w.ty);
            if (from) m_Scene.markers.push_back({Marker::WARP_FROM, w.fx, w.fy, landing, !errors.empty()});
            if (to && !MapChecks::LandingUnused(w))
                m_Scene.markers.push_back({Marker::WARP_TO, w.tx, w.ty, source, !errors.empty()});
        }
        for (const auto& zone : maps.AllZones())
            if (zone.map == m_Scene.map) m_Scene.zones.push_back(zone);
        for (auto& d : MapChecks::ZoneErrors(maps))
            if (std::any_of(m_Scene.zones.begin(), m_Scene.zones.end(),
                            [&](const Zone& z) { return d.text.rfind("zone \"" + z.id + "\"", 0) == 0; }))
                m_Scene.diagnostics.push_back(std::move(d));
        auto unreached = MapChecks::Unreached(m_Scene.map, warps, maps);
        if (!unreached.empty()) {   // another map may have, or get, a place where it can be reached
            m_Scene.neighbours.insert(maps.Names().begin(), maps.Names().end());
            for (const auto& w : warps)
                if (!MapChecks::IsGenerated(w.to)) m_Scene.neighbours.insert(w.to);
            m_Scene.neighbours.erase(m_Scene.map);
        }
        for (auto& d : unreached) m_Scene.diagnostics.push_back(std::move(d));
        for (auto& warning : MapChecks::Warnings(m_Scene.map, warps, maps)) m_Scene.diagnostics.push_back(std::move(warning));
    }

    const MapCatalog& m_Catalog;
    ImageSource& m_Images;
    const StoryHolds& m_Holds;
    Scene m_Scene;
    LayerFile m_Ground, m_Props;
    const MapLayers* m_Layers = nullptr;   // the MapSet's copy of both
    std::set<std::string> m_ReportedImages;
    std::map<std::string, std::pair<int, int>> m_Sizes;
    std::unordered_map<std::string, const LoadedImage*> m_Loaded;   // valid while nothing else loads that path
    std::vector<char> m_Solid;   // w * h: StaticSolid
    std::set<int> m_ReportedNpcs, m_ReportedTall;
};

}  // namespace

MapLayers ReadLayers(const std::string& map, const MapCatalog& catalog) {
    MapLayers out;
    auto read = [&](const char* suffix) {
        std::vector<MapGrid::CsvProblem> problems;
        LayerFile layer = ReadLayer(catalog.root + "/maps/" + map + suffix, problems);
        if (problems.empty() && layer.cells.empty()) problems.push_back({0, 0, 0, "the file is empty"});
        for (const auto& p : problems) {
            if (p.line == 0) out.problems.push_back({layer.path, 1, 1, true, p.text});
            else
                out.problems.push_back({layer.path, p.line, p.col, true,
                                        "not a number: \"" + p.text + "\" at " + Where(map, p.x, p.line - 1), p.x, p.line - 1});
        }
        out.readable = out.readable && problems.empty();
        return layer;
    };
    out.ground = read("_ground.csv");
    out.props = read("_props.csv");

    const MapLayer& g = out.ground.cells;
    const MapLayer& p = out.props.cells;
    bool rectangles = !g.empty() && !p.empty();
    for (const LayerFile* layer : {&out.ground, &out.props}) {
        Diagnostic odd;
        if (!OddRow(*layer, odd)) continue;
        out.problems.push_back(odd);
        rectangles = false;
    }
    // A blank line inside a layer is reported above; it also makes the counts differ.
    auto blankRow = [](const MapLayer& layer) {
        return std::any_of(layer.begin(), layer.end(), [](const auto& row) { return row.empty(); });
    };
    if (!g.empty() && !p.empty() && g.size() != p.size() && !blankRow(g) && !blankRow(p)) {
        const bool groundShort = g.size() < p.size();
        const size_t has = std::min(g.size(), p.size()), other = std::max(g.size(), p.size());
        out.problems.push_back({(groundShort ? out.ground : out.props).path, static_cast<int>(has), 1, true,
                                (other - has == 1 ? std::string("1 row is") : std::to_string(other - has) + " rows are") +
                                    " missing: this layer has " + std::to_string(has) + (has == 1 ? " row" : " rows") +
                                    ", the " + (groundShort ? "props" : "ground") + " layer has " + std::to_string(other),
                                0, static_cast<int>(has) - 1});
    }
    if (rectangles && g[0].size() != p[0].size()) {
        const bool groundShort = g[0].size() < p[0].size();
        const size_t has = std::min(g[0].size(), p[0].size()), other = std::max(g[0].size(), p[0].size());
        out.problems.push_back({(groundShort ? out.ground : out.props).path, 1, 1, true,
                                (other - has == 1 ? std::string("1 cell is") : std::to_string(other - has) + " cells are") +
                                    " missing in every row: this layer's rows have " + std::to_string(has) +
                                    (has == 1 ? " cell" : " cells") + ", the " + (groundShort ? "props" : "ground") +
                                    " layer's have " + std::to_string(other)});
    }
    out.sound = out.readable && rectangles && g.size() == p.size() && g[0].size() == p[0].size();

    auto unknown = [&](const LayerFile& layer, bool ground) {
        for (int y = 0; y < static_cast<int>(layer.cells.size()); ++y)
            for (int x = 0; x < static_cast<int>(layer.cells[y].size()); ++x) {
                const int id = layer.cells[y][x];
                if ((ground ? id == -1 : id <= 0) || catalog.Find(id, ground)) continue;   // nothing here, or known
                std::string text = "unknown id " + std::to_string(id) + " at ";
                if (const CatalogEntry* other = catalog.Find(id, !ground))
                    text = std::to_string(id) + " is " + WhatItIs(*other) + "; this is the " + (ground ? "ground" : "props") +
                           " layer. At ";
                out.problems.push_back(CellDiagnostic(layer, x, y, true, text + Where(map, x, y)));
            }
    };
    unknown(out.ground, true);
    unknown(out.props, false);
    return out;
}

std::vector<Sight::Cell> SightCells(const Marker& m) {
    std::istringstream text(m.text);   // "<direction> <cells seen>"
    std::string direction;
    int seen = 0;
    text >> direction >> seen;
    return Sight::Cells(m.x, m.y, direction, seen, [](int, int) { return true; });
}

std::string ImageOf(const CatalogEntry& e, ImageSource& images) {
    if (e.images.empty() || (e.kind == EntryKind::NPC && !e.npcVisible)) return "";
    if (e.kind != EntryKind::NPC) return e.images[0];
    return MapCatalog::NpcSprite(e.images[0], e.facing, [&](const std::string& p) { return !images.Load(p).missing; });
}

std::vector<glm::ivec2> CoveredCells(const CatalogEntry& e, ImageSource& images) {
    const std::string image = ImageOf(e, images);
    if (image.empty()) return {{0, 0}};
    const LoadedImage& img = images.Load(image);
    return CoveredCells(img, MapLayout::Place(e, 0, 0, img.ok ? img.rgba.w : 16, img.ok ? img.rgba.h : 16));
}

std::vector<size_t> ArtAt(const Scene& s, int x, int y) {
    std::vector<size_t> found;
    for (auto it = s.order.rbegin(); it != s.order.rend(); ++it) {
        const Sprite& sprite = s.sprites[*it];
        if (sprite.kind == EntryKind::TILE) continue;
        const auto& cells = s.covers.at(sprite.id);
        if ((sprite.x == x && sprite.y == y) ||
            std::find(cells.begin(), cells.end(), glm::ivec2(x - sprite.x, y - sprite.y)) != cells.end())
            found.push_back(*it);
    }
    return found;
}

Footprint FootprintOf(const Scene& s, size_t index) {
    const Sprite& sprite = s.sprites[index];
    Footprint f;
    f.id = sprite.id;
    f.placed = {sprite.x, sprite.y};
    for (const auto& c : s.covers.at(sprite.id)) {
        const glm::ivec2 cell = f.placed + c;
        if (cell.x < 0 || cell.y < 0 || cell.x >= s.w || cell.y >= s.h) continue;
        f.cells.push_back(cell);
        if (!s.blocked[static_cast<size_t>(cell.y) * s.w + cell.x]) f.walkable.push_back(cell);
    }
    return f;
}

// Props and vehicles are culled by their centre (ViewCull::MARGIN_PROPS), so a sprite
// reaching further than the margin pops in at the screen edge.
std::string TallPropWarning(const CatalogEntry& e, const WorldRect& rect) {
    const float reach = std::max(rect.w, rect.h) / 2;
    if (reach <= ViewCull::MARGIN_PROPS) return "";
    return "prop " + std::to_string(e.id) + " (" + fs::u8path(e.images[0]).filename().u8string() +
           "): " + std::to_string(static_cast<int>(reach)) + " world units from its centre to its edge, more than the " +
           std::to_string(static_cast<int>(ViewCull::MARGIN_PROPS)) +
           " the game keeps drawn off-screen; it pops in at the screen edge";
}

Scene Build(const std::string& mapName, const MapCatalog& catalog, ImageSource& images,
            const std::vector<ContentTools::Warp>& warps, const StoryHolds& holds, MapChecks::MapSet* maps) {
    if (maps) return Builder(mapName, catalog, images, holds).Run(warps, *maps);
    MapChecks::MapSet own(catalog);
    return Builder(mapName, catalog, images, holds).Run(warps, own);
}

}  // namespace MapPreview
