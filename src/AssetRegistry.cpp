#include "AssetRegistry.hpp"

#include "GameConfig.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <set>

namespace fs = std::filesystem;
using nlohmann::json;
using nlohmann::ordered_json;

namespace AssetRegistry {

namespace {

constexpr double TILE_Z = 0.1, FLAT_Z = 0.3, STANDING_Z = 0.8;   // as most tiles, the doormat and most props
constexpr int OFFSET_PER_PIXEL = 3;   // props.json gives offsets in thirds of a source pixel (MapCatalog)
constexpr int TILE_PIXELS = 16;

std::string Lower(std::string text) {
    for (char& c : text) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return text;
}

std::string Folder(const MapCatalog& catalog, bool ground) { return catalog.root + (ground ? "/tiles/" : "/props/"); }
std::string FileOf(const CatalogEntry& e) { return e.images.empty() ? "" : fs::u8path(e.images[0]).filename().u8string(); }

// Where the objects of the top-level array `key` are in `text`, which is valid JSON.
struct List {
    size_t open = std::string::npos;                  // its '['
    std::vector<std::pair<size_t, size_t>> entries;   // [from, to) of each object
};
List FindList(const std::string& text, const std::string& key) {
    List list;
    std::string last;   // the last string at the top level: the key, when a '[' follows
    int depth = 0;
    bool inside = false;
    size_t start = 0;
    for (size_t i = 0; i < text.size(); ++i) {
        const char c = text[i];
        if (c == '"') {
            const size_t from = i + 1;
            for (++i; i < text.size() && text[i] != '"'; ++i)
                if (text[i] == '\\') ++i;
            if (depth == 1) last = text.substr(from, i - from);
        } else if (c == '{' || c == '[') {
            if (c == '[' && depth == 1 && last == key) {
                list = {i, {}};
                inside = true;
            }
            if (c == '{' && depth == 2 && inside) start = i;
            ++depth;
        } else if (c == '}' || c == ']') {
            --depth;
            if (c == '}' && depth == 2 && inside) list.entries.push_back({start, i + 1});
            if (c == ']' && depth == 1) inside = false;
        }
    }
    return list;
}

void Fill(ordered_json& entry, const AssetForm& form) {
    entry["id"] = form.id;
    if (form.ground) {
        entry["texture"] = form.image;
        if (!entry.contains("zIndex")) entry["zIndex"] = TILE_Z;
        if (!entry.contains("yOffset")) entry["yOffset"] = 0.0;
        entry["walkable"] = form.kind != AssetForm::SOLID;
        return;
    }
    entry["comment"] = form.name;
    entry["textures"] = {form.image};
    entry["zIndex"] = form.kind == AssetForm::FLAT ? FLAT_Z : STANDING_Z;
    entry["dynamicZ"] = form.kind != AssetForm::FLAT;
    entry["walkable"] = form.kind != AssetForm::SOLID;
    entry["offsetX"] = static_cast<double>(form.right * OFFSET_PER_PIXEL);
    entry["offsetY"] = static_cast<double>(form.up * OFFSET_PER_PIXEL);
}

// A tile on one line, a prop with a line per field, as the files have them.
std::string Format(const ordered_json& entry, bool oneLine, const std::string& newline) {
    std::string text = "{";
    bool first = true;
    for (const auto& [key, value] : entry.items()) {
        text += first ? "" : ",";
        text += oneLine ? " " : newline + "      ";
        text += json(key).dump() + ": " + value.dump();
        first = false;
    }
    return text + (oneLine ? " }" : newline + "    }");
}

}  // namespace

std::vector<ImageFile> Images(const MapCatalog& catalog, bool ground) {
    std::set<std::string> used;
    for (const auto& e : catalog.Entries()) {
        if ((e.kind == EntryKind::TILE) != ground || e.kind == EntryKind::NPC) continue;   // items come from props/ too
        for (const auto& image : e.images) used.insert(fs::u8path(image).filename().u8string());
    }
    std::vector<ImageFile> files;
    std::error_code ec;
    for (const auto& file : fs::directory_iterator(fs::u8path(Folder(catalog, ground)), ec)) {
        const std::string name = file.path().filename().u8string();
        if (Lower(file.path().extension().u8string()) == ".png" && file.is_regular_file(ec)) files.push_back({name, used.count(name) > 0});
    }
    std::sort(files.begin(), files.end(), [](const ImageFile& a, const ImageFile& b) {
        return a.used != b.used ? b.used : Lower(a.name) < Lower(b.name);
    });
    return files;
}

int FreeId(const MapCatalog& catalog, bool ground) {
    for (int id = FIRST_ID; id <= LAST_ID; ++id)
        if (!catalog.Find(id, ground)) return id;
    return 0;
}

std::string Problem(const AssetForm& form, const MapCatalog& catalog, ImageSource& images) {
    if (form.image.empty()) return "choose a picture";
    const LoadedImage& image = images.Load(Folder(catalog, form.ground) + form.image);
    if (!image.ok || !image.problem.empty()) return form.image + ": " + image.problem;
    if (form.id == 0 && FreeId(catalog, form.ground) == 0)
        return "the ids " + std::to_string(FIRST_ID) + "-" + std::to_string(LAST_ID) + " are all used";
    if (form.ground) {
        if (image.rgba.w != TILE_PIXELS || image.rgba.h != TILE_PIXELS)
            return "a tile is 16 x 16 pixels; this picture is " + std::to_string(image.rgba.w) + " x " + std::to_string(image.rgba.h);
        return "";
    }
    if (form.name.find_first_not_of(' ') == std::string::npos) return "give the prop a name";
    for (const auto& e : catalog.Entries())
        if (e.kind == EntryKind::PROP && e.id != form.id && Lower(e.label) == Lower(form.name))
            return "prop " + std::to_string(e.id) + " already has that name";
    return "";
}

bool CanChange(const CatalogEntry& e) {
    return (e.kind == EntryKind::PROP || e.kind == EntryKind::TILE) && e.id >= FIRST_ID && e.id <= LAST_ID && e.images.size() == 1;
}

AssetForm FormOf(const CatalogEntry& e) {
    AssetForm form;
    form.ground = e.kind == EntryKind::TILE;
    form.id = e.id;
    form.image = FileOf(e);
    form.name = e.label;
    form.kind = !e.walkable ? AssetForm::SOLID : e.dynamicZ ? AssetForm::WALK_THROUGH : AssetForm::FLAT;
    form.right = static_cast<int>(std::lround(e.offsetX / GameConfig::SCALE));
    form.up = static_cast<int>(std::lround(e.offsetY / GameConfig::SCALE));
    return form;
}

bool Write(const std::string& text, const AssetForm& form, std::string& out, std::string& error) {
    const std::string key = form.ground ? "tiles" : "props", file = key + ".json";
    const json old = json::parse(text, nullptr, false);
    if (!old.is_object() || !old.contains(key) || !old[key].is_array()) {
        error = file + " can't be read";
        return false;
    }
    json expected = old;
    const List list = FindList(text, key);
    const std::string newline = text.find("\r\n") == std::string::npos ? "\n" : "\r\n";
    size_t index = 0;
    while (index < old[key].size() && !(old[key][index].is_object() && old[key][index].value("id", json()) == form.id)) ++index;
    if (list.open == std::string::npos || list.entries.size() != old[key].size()) {
        error = file + " has something in its list that isn't an entry";
        return false;
    }

    if (index < old[key].size()) {
        const auto [from, to] = list.entries[index];
        ordered_json entry = ordered_json::parse(text.substr(from, to - from));
        Fill(entry, form);
        expected[key][index] = json::parse(entry.dump());
        out = text.substr(0, from) + Format(entry, form.ground, newline) + text.substr(to);
    } else {
        ordered_json entry = ordered_json::object();
        Fill(entry, form);
        expected[key].push_back(json::parse(entry.dump()));
        const size_t at = list.entries.empty() ? list.open + 1 : list.entries.back().second;
        out = text.substr(0, at) + (list.entries.empty() ? "" : ",") + newline + "    " + Format(entry, form.ground, newline) + text.substr(at);
    }
    if (json::parse(out, nullptr, false) == expected) return true;
    error = file + " couldn't be changed safely; nothing was written";
    return false;
}

}  // namespace AssetRegistry
