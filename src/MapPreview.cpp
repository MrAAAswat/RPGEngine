#include "MapPreview.hpp"

#include "GameConfig.hpp"
#include "MapGrid.hpp"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>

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
namespace {

LayerFile ReadLayer(const std::string& path, std::vector<MapGrid::CsvProblem>& problems) {
    LayerFile layer;
    layer.path = path;
    layer.cells = MapGrid::LoadCsvChecked(path, problems);
    std::ifstream in(fs::u8path(path), std::ios::binary);
    for (std::string line; std::getline(in, line);) layer.lines.push_back(line);
    return layer;
}

Diagnostic CellDiagnostic(const LayerFile& layer, int x, int y, bool error, const std::string& text) {
    int col = 0;
    if (y >= 0 && y < static_cast<int>(layer.lines.size())) col = MapGrid::CellColumnInLine(layer.lines[y], x);
    return {layer.path, y + 1, std::max(col, 1), error, text, x, y};
}

std::string Where(const std::string& map, int x, int y) {
    return map + " (x " + std::to_string(x) + ", y " + std::to_string(y) + ") = line " + std::to_string(y + 1) +
           ", field " + std::to_string(x + 1);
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

const char* ImageField(EntryKind kind) { return kind == EntryKind::PROP ? "textures[0]" : "texture"; }

// Out of a generated map the game sends the player back where they came in
// (App::HandleOverworldWarping), so that landing in connections.txt is never used.
bool LandingUnused(const ContentTools::Warp& w) { return w.from.rfind("GENERATED_", 0) == 0; }

class Builder {
public:
    Builder(const std::string& map, const MapCatalog& catalog, ImageSource& images)
        : m_Catalog(catalog), m_Images(images) {
        m_Scene.map = map;
    }

    Scene Run(const std::vector<ContentTools::Warp>& warps) {
        MapLayers layers = ReadLayers(m_Scene.map, m_Catalog);
        m_Ground = std::move(layers.ground);
        m_Props = std::move(layers.props);
        m_Scene.diagnostics = std::move(layers.problems);
        m_Scene.readable = layers.readable;
        m_Scene.ground = m_Ground.cells;
        m_Scene.props = m_Props.cells;

        m_Scene.w = std::max(Width(m_Ground.cells), Width(m_Props.cells));
        m_Scene.h = static_cast<int>(std::max(m_Ground.cells.size(), m_Props.cells.size()));

        for (int y = 0; y < static_cast<int>(m_Ground.cells.size()); ++y)
            for (int x = 0; x < static_cast<int>(m_Ground.cells[y].size()); ++x) AddGround(x, y);
        for (int y = 0; y < static_cast<int>(m_Props.cells.size()); ++y)
            for (int x = 0; x < static_cast<int>(m_Props.cells[y].size()); ++x) AddProp(x, y);
        for (int y = 0; y < m_Scene.h; ++y)
            for (int x = 0; x < m_Scene.w; ++x)
                if (m_Catalog.StaticSolid(Ground(x, y), Prop(x, y))) m_Scene.markers.push_back({Marker::SOLID, x, y, ""});

        CheckWarps(warps);
        for (auto& sprite : m_Scene.sprites) sprite.order = &sprite - m_Scene.sprites.data();
        for (const auto& w : DepthOrder::CheckPairs(m_Scene.sprites)) {
            const Sprite& a = m_Scene.sprites[w.a];
            AtCell(a.kind == EntryKind::TILE ? m_Ground : m_Props, a.x, a.y, false, w.text);
        }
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

    // The image's size, reporting it once if it can't be loaded or drawn by the game.
    std::pair<int, int> ImageSize(const std::string& path, const CatalogEntry& e) {
        if (const auto known = m_Sizes.find(path); known != m_Sizes.end()) return known->second;   // one disk check per image
        const LoadedImage& img = m_Images.Load(path);
        if (!img.problem.empty() && m_ReportedImages.insert(path).second) {
            std::ostringstream text;
            text << img.problem << "; used by " << DataFile(e.kind) << ' ' << Noun(e.kind) << ' ' << e.id << ' '
                 << ImageField(e.kind);
            m_Scene.diagnostics.push_back({path, 1, 1, true, text.str()});
        }
        return m_Sizes[path] = img.ok ? std::pair{img.rgba.w, img.rgba.h} : std::pair{16, 16};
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
        if (!e.npcVisible) {
            m_Scene.markers.push_back({Marker::NPC_HIDDEN, x, y, std::to_string(e.id)});
            return;   // NPC::LoadSprites loads nothing for these
        }
        if (!e.visibleIf.is_null()) m_Scene.markers.push_back({Marker::NPC_COND, x, y, ""});
        if (e.sightRange > 0)
            m_Scene.markers.push_back({Marker::SIGHT, x, y, e.sightDirection + " " + std::to_string(e.sightRange)});
        const std::string base = e.images.empty() ? "" : e.images[0];
        const std::string sprite =
            MapCatalog::NpcSprite(base, e.facing, [&](const std::string& p) { return !m_Images.Load(p).missing; });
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

    // Props and vehicles are culled by their centre (Map.cpp:532), so a sprite
    // reaching further than the margin pops in at the screen edge.
    void CheckCulling(const CatalogEntry& e, const Sprite& s) {
        const std::string warning = TallPropWarning(e, s.rect);
        if (!warning.empty() && m_ReportedTall.insert(e.id).second) AtCell(m_Props, s.x, s.y, false, warning);
    }

    void CheckWarps(const std::vector<ContentTools::Warp>& warps) {
        for (const auto& w : warps) {
            if (w.from == m_Scene.map)
                m_Scene.markers.push_back(
                    {Marker::WARP_FROM, w.fx, w.fy, w.to + " " + std::to_string(w.tx) + "," + std::to_string(w.ty)});
            if (w.to == m_Scene.map && !LandingUnused(w)) m_Scene.markers.push_back({Marker::WARP_TO, w.tx, w.ty, ""});
        }
        for (const auto& p : WarpProblems(m_Scene.map, m_Ground.cells, m_Props.cells, m_Catalog, warps))
            AtCell(m_Props, p.x, p.y, true, p.text);
    }

    const MapCatalog& m_Catalog;
    ImageSource& m_Images;
    Scene m_Scene;
    LayerFile m_Ground, m_Props;
    std::set<std::string> m_ReportedImages;
    std::map<std::string, std::pair<int, int>> m_Sizes;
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
    if (rectangles && (g.size() != p.size() || g[0].size() != p[0].size()))
        out.problems.push_back({out.props.path, 1, 1, true,
                                "layers differ: ground is " + std::to_string(g[0].size()) + "x" + std::to_string(g.size()) +
                                    ", props is " + std::to_string(p[0].size()) + "x" + std::to_string(p.size())});

    auto unknown = [&](const LayerFile& layer, bool ground) {
        for (int y = 0; y < static_cast<int>(layer.cells.size()); ++y)
            for (int x = 0; x < static_cast<int>(layer.cells[y].size()); ++x) {
                const int id = layer.cells[y][x];
                if ((ground ? id == -1 : id <= 0) || catalog.Find(id, ground)) continue;   // nothing here, or known
                out.problems.push_back(
                    CellDiagnostic(layer, x, y, true, "unknown id " + std::to_string(id) + " at " + Where(map, x, y)));
            }
    };
    unknown(out.ground, true);
    unknown(out.props, false);
    return out;
}

std::vector<CellProblem> WarpProblems(const std::string& map, const MapLayer& ground, const MapLayer& props,
                                      const MapCatalog& catalog, const std::vector<ContentTools::Warp>& warps) {
    std::vector<CellProblem> problems;
    auto prop = [&](int x, int y) { return MapGrid::CellAt(props, x, y, -1); };
    auto solid = [&](int x, int y) { return catalog.StaticSolid(MapGrid::CellAt(ground, x, y, -1), prop(x, y)); };
    for (const auto& w : warps) {
        const std::string name = "warp " + w.from + " (x " + std::to_string(w.fx) + ", y " + std::to_string(w.fy) +
                                 ") -> " + w.to + " (x " + std::to_string(w.tx) + ", y " + std::to_string(w.ty) + "): ";
        if (w.from == map) {
            // The player stands on the source cell and bumps into a 990 next to it (Player.cpp:111).
            if (solid(w.fx, w.fy)) problems.push_back({w.fx, w.fy, name + "source cell is not walkable"});
            bool door = false;
            for (auto [dx, dy] : {std::pair{1, 0}, std::pair{-1, 0}, std::pair{0, 1}, std::pair{0, -1}})
                door |= prop(w.fx + dx, w.fy + dy) == GameConfig::PROP_INVISIBLE_DOOR;
            if (!door) problems.push_back({w.fx, w.fy, name + "no door (990) next to it, so it can never trigger"});
        }
        // Landing on a door (990) is how warps into buildings work: the player steps off it.
        if (w.to == map && !LandingUnused(w) && prop(w.tx, w.ty) != GameConfig::PROP_INVISIBLE_DOOR && solid(w.tx, w.ty))
            problems.push_back({w.tx, w.ty, name + "landing cell is not walkable"});
    }
    return problems;
}

// Props and vehicles are culled by their centre (Map.cpp:532), so a sprite
// reaching further than the margin pops in at the screen edge.
std::string TallPropWarning(const CatalogEntry& e, const WorldRect& rect) {
    const float reach = std::max(rect.w, rect.h) / 2;
    if (reach <= MapLayout::CULL_MARGIN_PROPS) return "";
    return "prop " + std::to_string(e.id) + " (" + fs::u8path(e.images[0]).filename().u8string() +
           "): " + std::to_string(static_cast<int>(reach)) + " world units from its centre to its edge, more than the " +
           std::to_string(static_cast<int>(MapLayout::CULL_MARGIN_PROPS)) +
           " the game keeps drawn off-screen; it pops in at the screen edge";
}

Scene Build(const std::string& mapName, const MapCatalog& catalog, ImageSource& images,
            const std::vector<ContentTools::Warp>& warps) {
    return Builder(mapName, catalog, images).Run(warps);
}

}  // namespace MapPreview
