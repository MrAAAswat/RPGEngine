#include "MapEditor.hpp"

#include "GameConfig.hpp"
#include "NewMap.hpp"
#include "MapGrid.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <set>

namespace MapEditor {

namespace {

constexpr int WALL = GameConfig::PROP_INVISIBLE_WALL, EMPTY = -1;

bool OnMap(const Scene& s, int x, int y) { return x >= 0 && y >= 0 && x < s.w && y < s.h; }
int IdAt(const Scene& s, int x, int y) { return MapGrid::CellAt(s.props, x, y, EMPTY); }
bool IsEmpty(const Scene& s, int x, int y) { return IdAt(s, x, y) <= 0; }   // the game skips 0 too
std::string At(int x, int y) { return std::to_string(x) + "," + std::to_string(y); }
std::string Count(size_t n, const std::string& thing) { return std::to_string(n) + " " + thing + (n == 1 ? "" : "s"); }

bool Contains(const std::vector<glm::ivec2>& cells, glm::ivec2 cell) {
    return std::find(cells.begin(), cells.end(), cell) != cells.end();
}

bool HasWarp(const Scene& s, int x, int y) {
    return std::any_of(s.markers.begin(), s.markers.end(), [&](const Marker& m) {
        return (m.kind == Marker::WARP_FROM || m.kind == Marker::WARP_TO) && m.x == x && m.y == y;
    });
}

std::string Lower(std::string text) {
    for (char& c : text) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return text;
}

// The front prop in another cell whose art covers (x, y); 0 if there is none.
int OtherPropOver(const Scene& s, int x, int y, glm::ivec2 than) {
    for (size_t i : MapPreview::ArtAt(s, x, y)) {
        const Sprite& sprite = s.sprites[i];
        if (sprite.kind == EntryKind::PROP && glm::ivec2(sprite.x, sprite.y) != than) return sprite.id;
    }
    return 0;
}

// "; 1,3 left open for a warp"
std::string LeftOpen(const std::vector<glm::ivec2>& cells) {
    if (cells.empty()) return "";
    std::string text = "; ";
    for (size_t i = 0; i < cells.size(); ++i) text += (i ? " and " : "") + At(cells[i].x, cells[i].y);
    return text + " left open for " + (cells.size() == 1 ? "a warp" : "warps");
}

}  // namespace

std::string Name(const MapCatalog& catalog, int id) {
    const CatalogEntry* e = catalog.Find(id, false);
    return std::to_string(id) + (e ? " " + e->label : " (unknown id)");
}

namespace {
std::vector<const CatalogEntry*> Matching(const MapCatalog& catalog, bool tiles, const std::string& search) {
    std::vector<const CatalogEntry*> found;
    const std::string wanted = Lower(search);
    for (const CatalogEntry& e : catalog.Entries()) {
        if ((e.kind == EntryKind::TILE) != tiles || e.id == WALL) continue;
        std::string text = std::to_string(e.id) + "\n" + e.label;
        if (!e.images.empty()) text += "\n" + std::filesystem::u8path(e.images[0]).filename().u8string();
        if (Lower(text).find(wanted) != std::string::npos) found.push_back(&e);
    }
    std::sort(found.begin(), found.end(), [](const CatalogEntry* a, const CatalogEntry* b) { return a->id < b->id; });
    return found;
}
}  // namespace

std::vector<const CatalogEntry*> Placeable(const MapCatalog& catalog, const std::string& search) {
    return Matching(catalog, false, search);
}
std::vector<const CatalogEntry*> Tiles(const MapCatalog& catalog, const std::string& search) {
    return Matching(catalog, true, search);
}

namespace {
std::string WhyNotBigger(const Scene& s, const Margins& grow, const std::string& named) {
    const int w = s.w + grow.left + grow.right, h = s.h + grow.top + grow.bottom;
    if (w > NewMaps::MAX_SIDE || h > NewMaps::MAX_SIDE)
        return "a map can be at most " + std::to_string(NewMaps::MAX_SIDE) + " cells wide and high";
    for (const MapLayer* layer : {&s.ground, &s.props}) {
        bool same = static_cast<int>(layer->size()) == s.h;
        for (const auto& row : *layer) same &= static_cast<int>(row.size()) == s.w;
        if (!same) return "the map can't grow until all rows of both files have the same length (see Problems)";
    }
    if ((grow.left > 0 || grow.top > 0) && !named.empty())
        return "the map can only grow to the right and the bottom: at the left or the top every cell would get new numbers, and these use them: " + named;
    return "";
}
}  // namespace

MapEdit PaintGround(const Scene& s, const MapCatalog& catalog, int id, const std::vector<glm::ivec2>& stroke,
                    const std::string& named) {
    MapEdit edit;
    edit.ground = true;
    const CatalogEntry* e = id == NO_TILE ? nullptr : catalog.Find(id, true);
    if (!e && id != NO_TILE) {
        edit.message = std::to_string(id) + " isn't a ground tile";
        return edit;
    }
    glm::ivec2 low(0, 0), high(s.w - 1, s.h - 1);
    for (const auto& c : stroke) {
        if (!e) break;   // only a tile makes the map bigger
        low = {std::min(low.x, c.x), std::min(low.y, c.y)};
        high = {std::max(high.x, c.x), std::max(high.y, c.y)};
    }
    const Margins grow{-low.x, -low.y, high.x - s.w + 1, high.y - s.h + 1};
    if (grow.Any()) {
        edit.message = WhyNotBigger(s, grow, named);
        if (!edit.message.empty()) return edit;
        edit.grow = grow;
    }
    std::set<std::pair<int, int>> seen;
    std::vector<glm::ivec2> open;
    for (const auto& c : stroke) {
        if ((!e && !OnMap(s, c.x, c.y)) || !seen.insert({c.x, c.y}).second || (OnMap(s, c.x, c.y) && MapGrid::CellAt(s.ground, c.x, c.y, NO_TILE) == id)) continue;
        if ((!e || !e->walkable) && HasWarp(s, c.x, c.y)) open.push_back(c);
        else edit.cells.push_back({c.x + grow.left, c.y + grow.top, id});
    }
    const std::string tile = e ? std::to_string(id) + " " + e->label : "no tile";
    if (!edit.cells.empty()) edit.message = "ground: " + Count(edit.cells.size(), "cell") + " to " + tile + LeftOpen(open);
    if (grow.Any())
        edit.message += "; the map is now " + std::to_string(s.w + grow.left + grow.right) + " x " + std::to_string(s.h + grow.top + grow.bottom);
    if (!edit.cells.empty()) return edit;
    edit.message = open.empty() ? "the ground there is already " + tile : "nothing painted" + LeftOpen(open);
    return edit;
}

std::vector<glm::ivec2> SameGround(const Scene& s, int x, int y) {
    if (!OnMap(s, x, y)) return {};
    const int id = MapGrid::CellAt(s.ground, x, y, NO_TILE);
    std::set<std::pair<int, int>> found{{y, x}};   // by (y, x), so row by row
    std::vector<glm::ivec2> todo{{x, y}};
    while (!todo.empty()) {
        const glm::ivec2 at = todo.back();
        todo.pop_back();
        for (const glm::ivec2 step : {glm::ivec2(1, 0), glm::ivec2(-1, 0), glm::ivec2(0, 1), glm::ivec2(0, -1)}) {
            const glm::ivec2 c = at + step;
            if (OnMap(s, c.x, c.y) && MapGrid::CellAt(s.ground, c.x, c.y, NO_TILE) == id && found.insert({c.y, c.x}).second)
                todo.push_back(c);
        }
    }
    std::vector<glm::ivec2> cells;
    for (const auto& [cy, cx] : found) cells.push_back({cx, cy});
    return cells;
}

MapEdit Place(const Scene& s, const MapCatalog& catalog, int id, int x, int y) {
    if (!OnMap(s, x, y)) return {{}, "that is outside the map"};
    const CatalogEntry* e = catalog.Find(id, false);
    if (!e || e->kind == EntryKind::TILE) return {{}, std::to_string(id) + " isn't a prop, an NPC or an item"};
    const int there = IdAt(s, x, y);
    if (!IsEmpty(s, x, y) && !(there == WALL && !e->walkable))
        return {{}, At(x, y) + " holds " + Name(catalog, there) + " (delete it first)"};
    if (!e->walkable && HasWarp(s, x, y))
        return {{}, "a warp uses " + At(x, y) + ", and " + Name(catalog, id) + " would block it"};
    return {{{x, y, id}}, "placed " + Name(catalog, id) + " at " + At(x, y)};
}

MapEdit Move(const Scene& s, const MapCatalog& catalog, glm::ivec2 from, glm::ivec2 to, bool withWalls) {
    if (!OnMap(s, from.x, from.y) || IsEmpty(s, from.x, from.y)) return {{}, "there is nothing to move"};
    if (to == from) return {};
    if (!OnMap(s, to.x, to.y)) return {{}, "that is outside the map"};
    const int id = IdAt(s, from.x, from.y);
    const CatalogEntry* e = catalog.Find(id, false);
    const bool solid = e ? !e->walkable : id == WALL;
    const glm::ivec2 step = to - from;
    std::vector<glm::ivec2> walls;
    if (withWalls && id != WALL) walls = WallsUnder(s, from.x, from.y).own;
    std::vector<glm::ivec2> leaving = walls;
    leaving.push_back(from);
    // Free once what moves has left: empty, or one of the cells it leaves.
    auto free = [&](glm::ivec2 c) { return IsEmpty(s, c.x, c.y) || Contains(leaving, c); };

    const std::string name = Name(catalog, id);
    const int there = IdAt(s, to.x, to.y);
    if (!free(to) && !(there == WALL && solid)) return {{}, At(to.x, to.y) + " holds " + Name(catalog, there)};
    if (solid && HasWarp(s, to.x, to.y)) return {{}, "a warp uses " + At(to.x, to.y) + ", and " + name + " would block it"};
    std::vector<glm::ivec2> landing, open;
    for (const auto& w : walls) {
        const glm::ivec2 c = w + step;
        if (!OnMap(s, c.x, c.y)) return {{}, "its wall at " + At(w.x, w.y) + " would go outside the map"};
        if (HasWarp(s, c.x, c.y)) open.push_back(c);
        else if (!free(c) && IdAt(s, c.x, c.y) != WALL)
            return {{}, "its wall at " + At(w.x, w.y) + " would land on " + Name(catalog, IdAt(s, c.x, c.y)) + " at " + At(c.x, c.y) +
                            " (move it without its walls, or move that first)"};
        else landing.push_back(c);
    }

    // The cells as they end up; only the ones that change are written.
    std::vector<CellChange> after;
    auto set = [&](glm::ivec2 c, int value) {
        for (auto& a : after)
            if (a.x == c.x && a.y == c.y) {
                a.id = value;
                return;
            }
        after.push_back({c.x, c.y, value});
    };
    for (const auto& c : leaving) set(c, EMPTY);
    for (const auto& c : landing) set(c, WALL);
    set(to, id);
    MapEdit edit;
    for (const auto& a : after)
        if (IdAt(s, a.x, a.y) != a.id) edit.cells.push_back(a);
    edit.message = "moved " + name + " from " + At(from.x, from.y) + " to " + At(to.x, to.y);
    if (walls.size() == 1) edit.message += " with its wall";
    else if (!walls.empty()) edit.message += " with its " + Count(walls.size(), "wall");
    edit.message += LeftOpen(open);
    if (e && e->patrols) edit.message += "; its patrol cells in npcs.json stay where they were";
    return edit;
}

std::string NpcNote(const CatalogEntry* e, const std::vector<std::string>& elsewhere, bool deleting) {
    if (!e || e->kind != EntryKind::NPC) return "";
    if (elsewhere.empty())
        return deleting ? "; it stood nowhere else, so it is gone from the game (Ctrl+Z puts it back)" : "";
    if (deleting) return "";
    std::string places;
    for (size_t i = 0; i < elsewhere.size(); ++i)
        places += (i == 0 ? "" : i + 1 == elsewhere.size() ? " and " : ", ") + elsewhere[i];
    return "; it also stands at " + places + ": the same person, in " + std::to_string(elsewhere.size() + 1) + " places";
}

MapEdit PaintWalls(const Scene& s, const std::vector<glm::ivec2>& stroke) {
    if (stroke.empty()) return {};
    const bool remove = IdAt(s, stroke[0].x, stroke[0].y) == WALL;
    MapEdit edit;
    std::vector<glm::ivec2> seen, open;
    for (const auto& c : stroke) {
        if (!OnMap(s, c.x, c.y) || Contains(seen, c)) continue;
        seen.push_back(c);
        if (remove) {
            if (IdAt(s, c.x, c.y) == WALL) edit.cells.push_back({c.x, c.y, EMPTY});
        } else if (IsEmpty(s, c.x, c.y)) {
            if (HasWarp(s, c.x, c.y)) open.push_back(c);
            else edit.cells.push_back({c.x, c.y, WALL});
        }
    }
    if (!edit.cells.empty()) edit.message = (remove ? "removed " : "placed ") + Count(edit.cells.size(), "wall") + LeftOpen(open);
    else edit.message = "walls go on empty cells only" + LeftOpen(open);
    return edit;
}

std::vector<glm::ivec2> Pick(const Scene& s, int x, int y) {
    std::vector<glm::ivec2> found;
    if (!OnMap(s, x, y)) return found;
    for (size_t i : MapPreview::ArtAt(s, x, y)) {
        const glm::ivec2 cell(s.sprites[i].x, s.sprites[i].y);
        if (!Contains(found, cell)) found.push_back(cell);
    }
    if (!IsEmpty(s, x, y) && !Contains(found, {x, y})) found.push_back({x, y});
    return found;
}

glm::ivec2 PickNext(const Scene& s, int x, int y, glm::ivec2 current) {
    const auto found = Pick(s, x, y);
    if (found.empty()) return {-1, -1};
    const auto it = std::find(found.begin(), found.end(), current);
    return it == found.end() || it + 1 == found.end() ? found[0] : *(it + 1);
}

Footprint FootprintIn(const Scene& s, int x, int y) {
    for (size_t i : MapPreview::ArtAt(s, x, y))
        if (s.sprites[i].x == x && s.sprites[i].y == y) return MapPreview::FootprintOf(s, i);
    if (!OnMap(s, x, y) || IsEmpty(s, x, y)) return {};
    return {IdAt(s, x, y), {x, y}, {{x, y}}, {}};
}

Walls WallsUnder(const Scene& s, int x, int y) {
    Walls walls;
    for (const auto& c : FootprintIn(s, x, y).cells) {
        if (c == glm::ivec2(x, y) || IdAt(s, c.x, c.y) != WALL) continue;
        (OtherPropOver(s, c.x, c.y, {x, y}) == 0 ? walls.own : walls.shared).push_back(c);
    }
    return walls;
}

MapEdit WallGreen(const Scene& s, const MapCatalog& catalog, int x, int y) {
    MapEdit edit;
    std::vector<glm::ivec2> open;
    for (const auto& c : FootprintIn(s, x, y).walkable) {
        if (!IsEmpty(s, c.x, c.y)) continue;   // such as a doormat
        if (HasWarp(s, c.x, c.y)) open.push_back(c);
        else edit.cells.push_back({c.x, c.y, WALL});
    }
    const std::string name = Name(catalog, IdAt(s, x, y));
    if (edit.cells.empty()) edit.message = name + " covers no walkable cells that are empty" + LeftOpen(open);
    else edit.message = "placed " + Count(edit.cells.size(), "wall") + " under " + name + LeftOpen(open);
    return edit;
}

MapEdit Delete(const Scene& s, const MapCatalog& catalog, int x, int y, bool withWalls) {
    if (!OnMap(s, x, y) || IsEmpty(s, x, y)) return {{}, "there is nothing to delete"};
    const int id = IdAt(s, x, y);
    const CatalogEntry* e = catalog.Find(id, false);
    MapEdit edit{{{x, y, EMPTY}}, "deleted " + Name(catalog, id) + " at " + At(x, y)};
    if (withWalls) {
        const auto own = WallsUnder(s, x, y).own;
        for (const auto& c : own) edit.cells.push_back({c.x, c.y, EMPTY});
        if (own.size() == 1) edit.message += " and its wall";
        else if (!own.empty()) edit.message += " and its " + Count(own.size(), "wall");
    }
    for (const auto& c : FootprintIn(s, x, y).cells) {
        const int there = IdAt(s, c.x, c.y);
        const CatalogEntry* other = c == glm::ivec2(x, y) ? nullptr : catalog.Find(there, false);
        if (!other || (other->kind == EntryKind::PROP && there != GameConfig::PROP_INVISIBLE_DOOR)) continue;
        edit.message += "; " + Name(catalog, there) + " at " + At(c.x, c.y) + " stays";
    }
    const int above = OtherPropOver(s, x, y, {x, y});
    if (above != 0 && e && !e->walkable && !catalog.StaticSolid(MapGrid::CellAt(s.ground, x, y, EMPTY), EMPTY))
        edit.message += "; " + At(x, y) + ", under " + Name(catalog, above) + ", can now be walked on";
    return edit;
}

}  // namespace MapEditor
