#include "MapEditor.hpp"

#include "GameConfig.hpp"
#include "NewMap.hpp"
#include "MapGrid.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <glm/glm.hpp>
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

std::string Plainly(const std::string& message, const MapCatalog& catalog) {
    auto digit = [](char c) { return std::isdigit(static_cast<unsigned char>(c)) != 0; };
    auto alnum = [](char c) { return std::isalnum(static_cast<unsigned char>(c)) != 0; };
    std::string out;
    for (size_t i = 0; i < message.size();) {
        if (!digit(message[i]) || (i > 0 && (alnum(message[i - 1]) || message[i - 1] == ','))) {
            out += message[i++];
            continue;
        }
        size_t j = i;
        while (j < message.size() && digit(message[j])) ++j;
        const CatalogEntry* e = j - i <= 6 ? catalog.Find(std::atoi(message.substr(i, j - i).c_str()), false) : nullptr;
        if (e && !e->label.empty() && message.compare(j, 1 + e->label.size(), " " + e->label) == 0) {
            out += DisplayName(*e);
            i = j + 1 + e->label.size();
        } else if (message.compare(j, 13, " (unknown id)") == 0) {
            out += "something the game doesn't know";
            i = j + 13;
        } else {
            out.append(message, i, j - i);
            i = j;
        }
    }
    // "(the file as it was: mapview/backup/x.csv)"
    for (size_t open = out.find(" ("); open != std::string::npos; open = out.find(" (", open + 1)) {
        const size_t close = out.find(')', open);
        if (close == std::string::npos) break;
        const std::string inside = out.substr(open + 2, close - open - 2);
        if (inside.find('/') == std::string::npos && inside.find('\\') == std::string::npos) continue;
        out.erase(open, close + 1 - open);
        open = open == 0 ? 0 : open - 1;
    }
    return out;
}

namespace {
std::vector<const CatalogEntry*> Matching(const MapCatalog& catalog, bool tiles, const std::string& search) {
    std::vector<const CatalogEntry*> found;
    const std::string wanted = Lower(search);
    for (const CatalogEntry& e : catalog.Entries()) {
        if ((e.kind == EntryKind::TILE) != tiles || e.id == WALL) continue;
        std::string text = std::to_string(e.id) + "\n" + e.label + "\n" + DisplayName(e);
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

PaletteTab TabOf(const CatalogEntry& e) {
    switch (e.kind) {
    case EntryKind::NPC: return PaletteTab::PEOPLE;
    case EntryKind::ITEM: return PaletteTab::ITEMS;
    case EntryKind::TILE: return PaletteTab::TILES;
    default: return PaletteTab::PROPS;
    }
}

const char* TabName(PaletteTab tab) {
    switch (tab) {
    case PaletteTab::PEOPLE: return "People";
    case PaletteTab::ITEMS: return "Items";
    case PaletteTab::TILES: return "Tiles";
    default: return "Props";
    }
}

namespace {
bool IsUpper(char c) { return std::isupper(static_cast<unsigned char>(c)) != 0; }
bool IsLower(char c) { return std::islower(static_cast<unsigned char>(c)) != 0; }
bool IsDigit(char c) { return std::isdigit(static_cast<unsigned char>(c)) != 0; }

// PROP_PC, TABLE: capitals, digits and underscores only, as code names a constant.
bool LooksLikeAConstant(const std::string& text) {
    bool letter = false;
    for (char c : text) {
        if (IsUpper(c)) letter = true;
        else if (!IsDigit(c) && c != '_') return false;
    }
    return letter;
}

std::string FileNameOf(const std::string& path) { return std::filesystem::u8path(path).filename().u8string(); }

// "ComputerChairBack.png": a comment that is an image's file name.
bool LooksLikeAFile(const std::string& text) {
    const std::string lower = Lower(text);
    for (const char* extension : {".png", ".jpg", ".bmp"})
        if (lower.size() > std::strlen(extension) && lower.compare(lower.size() - std::strlen(extension), std::string::npos, extension) == 0)
            return true;
    return false;
}

bool AllCapitals(const std::string& word) {
    return std::any_of(word.begin(), word.end(), IsUpper) && std::all_of(word.begin(), word.end(), IsUpper);
}
}  // namespace

std::string Words(const std::string& fileName) {
    std::string stem = fileName;
    if (const size_t dot = stem.rfind('.'); dot != std::string::npos && dot > 0) stem = stem.substr(0, dot);
    std::vector<std::string> words;
    std::string word;
    auto flush = [&] {
        if (!word.empty()) words.push_back(word);
        word.clear();
    };
    for (size_t i = 0; i < stem.size(); ++i) {
        const char c = stem[i];
        if (c == '_' || c == '-' || c == ' ' || c == '.') {
            flush();
            continue;
        }
        if (!word.empty()) {
            const char p = word.back();
            const bool camel = IsLower(p) && IsUpper(c);                                                  // fileName
            const bool acronym = IsUpper(p) && IsUpper(c) && i + 1 < stem.size() && IsLower(stem[i + 1]);   // NTUTBall
            const bool digits = IsDigit(p) != IsDigit(c) && !(IsDigit(c) && AllCapitals(word));          // Water1, but TA0
            if (camel || acronym || digits) flush();
        }
        word += c;
    }
    flush();
    std::string out;
    for (size_t i = 0; i < words.size(); ++i) {
        std::string w = words[i];
        const bool capitals = w.size() > 1 && std::none_of(w.begin(), w.end(), IsLower) &&
                              std::any_of(w.begin(), w.end(), IsUpper);   // NTUT stays as it is
        if (!capitals) {
            w = Lower(w);
            if (i == 0) w[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(w[0])));
        }
        out += (i ? " " : "") + w;
    }
    return out;
}

std::string DisplayName(const CatalogEntry& e) {
    switch (e.kind) {
    case EntryKind::NPC:
        if (!e.name.empty()) return e.name;
        return e.images.empty() ? e.label : Words(FileNameOf(e.images[0]));
    case EntryKind::ITEM: return e.label.empty() && !e.images.empty() ? Words(FileNameOf(e.images[0])) : e.label;
    case EntryKind::TILE: return e.images.empty() ? Words(e.label) : Words(FileNameOf(e.images[0]));
    default: break;
    }
    if (LooksLikeAFile(e.label)) return Words(e.label);
    if (!e.label.empty() && !LooksLikeAConstant(e.label)) return e.label;   // a comment a person wrote
    if (!e.images.empty()) return Words(FileNameOf(e.images[0]));
    std::string constant = e.label;   // PROP_INVISIBLE_DOOR: "Invisible door"
    for (const char* prefix : {"PROP_", "TILE_", "NPC_", "ITEM_"})
        if (constant.rfind(prefix, 0) == 0 && constant.size() > std::strlen(prefix)) constant = constant.substr(std::strlen(prefix));
    std::string words = Lower(constant);
    std::replace(words.begin(), words.end(), '_', ' ');
    if (!words.empty()) words[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(words[0])));
    return words.empty() ? std::to_string(e.id) : words;
}

std::vector<const CatalogEntry*> Palette(const MapCatalog& catalog, PaletteTab tab, const std::string& search) {
    std::vector<const CatalogEntry*> found;
    for (const CatalogEntry* e : Matching(catalog, tab == PaletteTab::TILES, search))
        if (TabOf(*e) == tab) found.push_back(e);
    std::vector<std::pair<std::string, const CatalogEntry*>> named;
    for (const CatalogEntry* e : found) named.emplace_back(Lower(DisplayName(*e)), e);
    std::stable_sort(named.begin(), named.end(), [](const auto& a, const auto& b) {
        return a.first != b.first ? a.first < b.first : a.second->id < b.second->id;
    });
    for (size_t i = 0; i < named.size(); ++i) found[i] = named[i].second;
    return found;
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

std::string TriggerNote(const nlohmann::json& triggers, const Scene& s, const MapEdit& edit) {
    if (edit.ground || edit.grow.left > 0 || edit.grow.top > 0 || !triggers.is_object() || !triggers.contains("triggers") ||
        !triggers["triggers"].is_array())
        return "";
    // An event field is written as a number or as text ("x": 1, "x": "1").
    auto number = [](const nlohmann::json& v, int& out) {
        if (v.is_number_integer()) {
            out = v.get<int>();
            return true;
        }
        const std::string text = v.is_string() ? v.get<std::string>() : "";
        if (text.empty() || text.find_first_not_of("0123456789") != std::string::npos || text.size() > 6) return false;
        out = std::stoi(text);
        return true;
    };
    std::string note;
    for (const auto& t : triggers["triggers"]) {
        int x = 0, y = 0, prop = 0;
        if (!t.is_object() || !t.contains("x") || !t.contains("y") || !number(t["x"], x) || !number(t["y"], y)) continue;
        if (t.contains("map") && t["map"] != s.map) continue;
        const bool named = t.contains("prop") && number(t["prop"], prop);
        for (const auto& c : edit.cells) {
            if (c.x != x || c.y != y || MapGrid::CellAt(s.props, x, y, -1) == c.id) continue;
            std::string why;   // examining the cell gives the id there, if it is above 0
            if (c.id <= 0) why = "nothing is there now";
            else if (named && c.id != prop) why = "prop " + std::to_string(prop) + " isn't there now";
            else continue;
            const std::string id = t.contains("id") && t["id"].is_string() ? t["id"].get<std::string>() : "with no id";
            note += "; the trigger \"" + id + "\" waits for cell " + std::to_string(x) + "," + std::to_string(y) +
                    " to be examined, and " + why + ": change its x and y in triggers.json";
        }
    }
    return note;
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

// ---- Many things at once ----

namespace {
// The cells of `cells` that hold something, each once, in the order given.
std::vector<glm::ivec2> Things(const Scene& s, const std::vector<glm::ivec2>& cells) {
    std::vector<glm::ivec2> things;
    for (const auto& c : cells)
        if (OnMap(s, c.x, c.y) && !IsEmpty(s, c.x, c.y) && !Contains(things, c)) things.push_back(c);
    return things;
}

// "4 things and 3 walls", "2 walls", "1 thing"
std::string WhatMoves(const Scene& s, const std::vector<glm::ivec2>& cells) {
    size_t walls = 0;
    for (const auto& c : cells) walls += IdAt(s, c.x, c.y) == WALL ? 1 : 0;
    const size_t things = cells.size() - walls;
    if (things == 0) return Count(walls, "wall");
    return Count(things, "thing") + (walls ? " and " + Count(walls, "wall") : "");
}

// "2 cells right and 1 cell down"
std::string Direction(glm::ivec2 by) {
    std::string text;
    if (by.x != 0) text = Count(static_cast<size_t>(std::abs(by.x)), "cell") + (by.x > 0 ? " right" : " left");
    if (by.y != 0) text += (text.empty() ? "" : " and ") + Count(static_cast<size_t>(std::abs(by.y)), "cell") + (by.y > 0 ? " down" : " up");
    return text;
}

// "a and b", "a, b and c"
std::string Listed(const std::vector<std::string>& names) {
    std::string text;
    for (size_t i = 0; i < names.size(); ++i) text += (i == 0 ? "" : i + 1 == names.size() ? " and " : ", ") + names[i];
    return text;
}
}  // namespace

std::vector<glm::ivec2> InRect(const Scene& s, glm::ivec2 a, glm::ivec2 b) {
    const glm::ivec2 low = glm::max(glm::min(a, b), glm::ivec2(0, 0));
    const glm::ivec2 high = glm::min(glm::max(a, b), glm::ivec2(s.w - 1, s.h - 1));
    std::vector<glm::ivec2> cells;
    for (int y = low.y; y <= high.y; ++y)
        for (int x = low.x; x <= high.x; ++x)
            if (!IsEmpty(s, x, y)) cells.push_back({x, y});
    return cells;
}

std::vector<glm::ivec2> OwnWalls(const Scene& s, const std::vector<glm::ivec2>& cells) {
    const auto things = Things(s, cells);
    std::vector<glm::ivec2> walls;
    for (const auto& t : things) {
        if (IdAt(s, t.x, t.y) == WALL) continue;
        for (const auto& c : FootprintIn(s, t.x, t.y).cells) {
            if (c == t || IdAt(s, c.x, c.y) != WALL || Contains(things, c) || Contains(walls, c)) continue;
            bool others = false;   // a prop that stays covers it too
            for (size_t i : MapPreview::ArtAt(s, c.x, c.y)) {
                const Sprite& sprite = s.sprites[i];
                others |= sprite.kind == EntryKind::PROP && !Contains(things, {sprite.x, sprite.y});
            }
            if (!others) walls.push_back(c);
        }
    }
    return walls;
}

MapEdit MoveMany(const Scene& s, const MapCatalog& catalog, const std::vector<glm::ivec2>& cells, glm::ivec2 by,
                 bool withWalls) {
    const auto things = Things(s, cells);
    if (things.empty()) return {{}, "there is nothing to move"};
    if (by == glm::ivec2(0, 0)) return {};
    if (things.size() == 1) return Move(s, catalog, things[0], things[0] + by, withWalls);
    const auto carried = withWalls ? OwnWalls(s, things) : std::vector<glm::ivec2>();
    std::vector<glm::ivec2> leaving = things;
    leaving.insert(leaving.end(), carried.begin(), carried.end());
    auto free = [&](glm::ivec2 c) { return IsEmpty(s, c.x, c.y) || Contains(leaving, c); };

    std::vector<CellChange> landing;
    std::vector<glm::ivec2> open;
    std::vector<std::string> patrols;
    for (const auto& from : leaving) {
        const glm::ivec2 to = from + by;
        const int id = IdAt(s, from.x, from.y);
        const std::string name = Name(catalog, id) + " at " + At(from.x, from.y);
        if (!OnMap(s, to.x, to.y)) return {{}, name + " would go outside the map"};
        const int there = IdAt(s, to.x, to.y);
        if (id == WALL) {   // walls stay off warps, as Move's do
            if (HasWarp(s, to.x, to.y)) open.push_back(to);
            else if (!free(to) && there != WALL) return {{}, "the wall at " + At(from.x, from.y) + " would land on " + Name(catalog, there) + " at " + At(to.x, to.y)};
            else landing.push_back({to.x, to.y, WALL});
            continue;
        }
        const CatalogEntry* e = catalog.Find(id, false);
        const bool solid = e && !e->walkable;   // as Move: an unknown id doesn't block
        if (!free(to) && !(there == WALL && solid)) return {{}, name + " would land on " + Name(catalog, there) + " at " + At(to.x, to.y)};
        if (solid && HasWarp(s, to.x, to.y)) return {{}, "a warp uses " + At(to.x, to.y) + ", and " + name + " would block it"};
        landing.push_back({to.x, to.y, id});
        if (e && e->patrols) patrols.push_back(Name(catalog, id));
    }

    std::vector<CellChange> after;   // the cells as they end up; only the ones that change are written
    auto set = [&](glm::ivec2 c, int value) {
        for (auto& a : after)
            if (a.x == c.x && a.y == c.y) {
                a.id = value;
                return;
            }
        after.push_back({c.x, c.y, value});
    };
    for (const auto& c : leaving) set(c, EMPTY);
    for (const auto& c : landing) set({c.x, c.y}, c.id);
    MapEdit edit;
    for (const auto& a : after)
        if (IdAt(s, a.x, a.y) != a.id) edit.cells.push_back(a);
    edit.message = "moved " + WhatMoves(s, leaving) + " " + Direction(by) + LeftOpen(open);
    if (!patrols.empty())
        edit.message += "; the patrol cells of " + Listed(patrols) + " in npcs.json stay where they were";
    return edit;
}

MapEdit DeleteMany(const Scene& s, const MapCatalog& catalog, const std::vector<glm::ivec2>& cells, bool withWalls) {
    const auto things = Things(s, cells);
    if (things.empty()) return {{}, "there is nothing to delete"};
    if (things.size() == 1) return Delete(s, catalog, things[0].x, things[0].y, withWalls);
    std::vector<glm::ivec2> gone = things;
    if (withWalls)
        for (const auto& c : OwnWalls(s, things)) gone.push_back(c);
    MapEdit edit;
    for (const auto& c : gone) edit.cells.push_back({c.x, c.y, EMPTY});
    edit.message = "deleted " + WhatMoves(s, gone);
    return edit;
}

Clip Copy(const Scene& s, const std::vector<glm::ivec2>& cells, bool withWalls) {
    std::vector<glm::ivec2> taken = Things(s, cells);
    if (withWalls)
        for (const auto& c : OwnWalls(s, taken)) taken.push_back(c);
    Clip clip;
    if (taken.empty()) return clip;
    glm::ivec2 low = taken[0], high = taken[0];
    for (const auto& c : taken) {
        low = glm::min(low, c);
        high = glm::max(high, c);
    }
    std::sort(taken.begin(), taken.end(), [](glm::ivec2 a, glm::ivec2 b) { return a.y != b.y ? a.y < b.y : a.x < b.x; });
    for (const auto& c : taken) clip.cells.push_back({c.x - low.x, c.y - low.y, IdAt(s, c.x, c.y)});
    clip.w = high.x - low.x + 1;
    clip.h = high.y - low.y + 1;
    return clip;
}

MapEdit Stamp(const Scene& s, const MapCatalog& catalog, const Clip& clip, glm::ivec2 at) {
    if (clip.Empty()) return {{}, "nothing was copied (select something and press Ctrl+C)"};
    MapEdit edit;
    std::vector<glm::ivec2> open, walls;
    std::vector<std::string> people;
    for (const auto& c : clip.cells) {
        const glm::ivec2 to = at + glm::ivec2(c.x, c.y);
        if (!OnMap(s, to.x, to.y)) return {{}, "it doesn't fit: " + At(to.x, to.y) + " is outside the map"};
        if (c.id == WALL) {   // on empty cells, off warps
            const int there = IdAt(s, to.x, to.y);
            if (HasWarp(s, to.x, to.y)) open.push_back(to);
            else if (there == WALL) continue;
            else if (!IsEmpty(s, to.x, to.y)) return {{}, "a wall would land on " + Name(catalog, there) + " at " + At(to.x, to.y)};
            else {
                edit.cells.push_back({to.x, to.y, WALL});
                walls.push_back(to);
            }
            continue;
        }
        const MapEdit one = Place(s, catalog, c.id, to.x, to.y);
        if (one.cells.empty()) return {{}, "it can't go there: " + one.message};
        edit.cells.push_back(one.cells[0]);
        const CatalogEntry* e = catalog.Find(c.id, false);
        if (e && e->kind == EntryKind::NPC && std::find(people.begin(), people.end(), Name(catalog, c.id)) == people.end())
            people.push_back(Name(catalog, c.id));
    }
    if (edit.cells.empty()) {
        edit.message = "there is nothing to paste there" + LeftOpen(open);
        return edit;
    }
    const size_t things = edit.cells.size() - walls.size();
    edit.message = "pasted " + (things ? Count(things, "thing") + (walls.empty() ? "" : " and ") : "") +
                   (walls.empty() ? "" : Count(walls.size(), "wall")) + " at " + At(at.x, at.y) + LeftOpen(open);
    if (people.size() == 1) edit.message += "; " + people[0] + " is the same person, now in one more place";
    else if (!people.empty()) edit.message += "; " + Listed(people) + " are the same people, now in one more place";
    return edit;
}

}  // namespace MapEditor
