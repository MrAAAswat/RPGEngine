#pragma once
#include <string>
#include <unordered_map>
#include <vector>
#include <nlohmann/json.hpp>
#include "Map.hpp"   // for ItemProperties (or move the struct here)

// Item definitions from items.json: name, category, prices, textures.
class ItemDatabase {
public:
    static void Load(const std::string& jsonPath);
    static const ItemProperties& GetProperties(const std::string& name);
    static bool Has(const std::string& name) { return s_Database.count(name) > 0; }
    static std::vector<std::string> Names();   // sorted

private:
    inline static std::unordered_map<std::string, ItemProperties> s_Database;
};
