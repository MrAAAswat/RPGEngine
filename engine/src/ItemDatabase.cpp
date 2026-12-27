#include "ItemDatabase.hpp"
#include "Fields.hpp"
#include "ResourcePaths.hpp"
#include <algorithm>
#include <fstream>
#include <nlohmann/json.hpp>
#include "Util/Logger.hpp"
#include "Map.hpp"              // for Map::StringToCategory
#include "GameConfig.hpp"       // if PROP_DIR is defined there; if not, define it yourself

using json = nlohmann::json;    // <-- allow bare 'json'

// If PROP_DIR is not defined anywhere, define it here.
// It should match the folder where item textures are stored.
#ifndef PROP_DIR
#define PROP_DIR ResourcePaths::Root() + "/items/"
#endif

void ItemDatabase::Load(const std::string& jsonPath) {
    std::ifstream file(jsonPath);
    if (!file.is_open()) {
        LOG_ERROR("ItemDatabase: could not open '{}'", jsonPath);
        return;
    }

    json root;
    try {
        file >> root;
    } catch (const json::exception& e) {
        LOG_ERROR("ItemDatabase: JSON parse error in '{}': {}", jsonPath, e.what());
        return;
    }
    if (!root.is_object() || !root.contains("items") || !root["items"].is_array()) {
        LOG_ERROR("ItemDatabase: '{}' missing \"items\" array", jsonPath);
        return;
    }

    for (const auto& entry : root["items"]) {
        const Fields f(entry);   // MapCatalog names the values of the wrong type
        ItemProperties props;
        const std::string picture = f.Text("shopTexture", "");
        props.shopTexturePath = picture.empty() ? "" : PROP_DIR + picture;   // "": the shop and the bag show none
        props.name        = f.Text("name", "");
        props.category    = Map::StringToCategory(f.Text("category", "GENERAL"));
        props.buyPrice    = f.Whole("buyPrice", 0);
        props.sellPrice   = f.Whole("sellPrice", 0);
        if (props.name.empty()) continue;   // nothing can name it: MapCatalog says so

        if (entry.contains("found") && entry["found"].is_array())
            for (const auto& line : entry["found"])
                if (line.is_string()) props.found.push_back(line.get<std::string>());

        s_Database[props.name] = props;
    }
    LOG_INFO("ItemDatabase loaded {} items", s_Database.size());
}

const ItemProperties& ItemDatabase::GetProperties(const std::string& name) {
    static ItemProperties empty;
    auto it = s_Database.find(name);
    return (it != s_Database.end()) ? it->second : empty;
}
std::vector<std::string> ItemDatabase::Names() {
    std::vector<std::string> names;
    for (const auto& [name, item] : s_Database) names.push_back(name);
    std::sort(names.begin(), names.end());
    return names;
}
