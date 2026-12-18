#include "NewMap.hpp"

#include "ContentTools.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;

namespace NewMaps {

namespace {

std::string Lower(std::string text) {
    for (char& c : text) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return text;
}

// Every cell `id`, three characters wide as the other maps have them.
std::string Layer(int w, int h, int id) {
    const std::string number = std::to_string(id);
    const std::string cell = std::string(number.size() < 3 ? 3 - number.size() : 0, ' ') + number;
    std::string row;
    for (int x = 0; x < w; ++x) row += (x ? "," : "") + cell;
    std::string text;
    for (int y = 0; y < h; ++y) text += row + "\n";
    return text;
}

}  // namespace

std::string Problem(const NewMap& map, const MapCatalog& catalog) {
    const std::string& name = map.name;
    if (name.empty()) return "give the map a name";
    const auto allowed = [](char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_'; };
    if (!std::all_of(name.begin(), name.end(), allowed) || (name[0] >= '0' && name[0] <= '9') || name[0] == '_')
        return "the name can have the letters a-z, digits and _, and starts with a letter";
    if (name.size() > 40) return "the name is too long";
    const std::string lower = Lower(name);
    if (lower.rfind("generated_", 0) == 0) return "names that start with GENERATED_ are for maps the game makes itself";
    for (const auto& other : ContentTools::MapNames(catalog.root))
        if (Lower(other) == lower) return "there is already a map \"" + other + "\"";
    if (map.w < 1 || map.h < 1 || map.w > MAX_SIDE || map.h > MAX_SIDE)
        return "width and height must be from 1 to " + std::to_string(MAX_SIDE);
    if (!catalog.Find(map.tile, true)) return "choose a ground tile";
    return "";
}

bool Create(const NewMap& map, const MapCatalog& catalog, std::string& error) {
    error = Problem(map, catalog);
    if (!error.empty()) return false;
    const fs::path base = fs::u8path(catalog.root) / "maps";
    const fs::path ground = base / (map.name + "_ground.csv"), props = base / (map.name + "_props.csv");
    std::error_code ec;
    for (const auto& file : {ground, props})
        if (fs::exists(file, ec)) {
            error = file.filename().u8string() + " is already there";
            return false;
        }
    auto write = [](const fs::path& file, const std::string& text) {
        std::ofstream out(file, std::ios::binary);
        out << text;
        out.close();
        return static_cast<bool>(out);
    };
    // The props first: a map is listed once it has its ground layer.
    if (write(props, Layer(map.w, map.h, -1)) && write(ground, Layer(map.w, map.h, map.tile))) return true;
    error = "can't write " + base.generic_u8string();
    fs::remove(props, ec);
    fs::remove(ground, ec);
    return false;
}

}  // namespace NewMaps
