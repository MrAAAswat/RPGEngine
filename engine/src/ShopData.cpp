#include "ShopData.hpp"
#include "ItemDatabase.hpp"
#include "ResourcePaths.hpp"
#include <fstream>
#include <nlohmann/json.hpp>

std::vector<ShopItem> ReadShopItems(const nlohmann::json& list) {
    std::vector<ShopItem> items;
    if (!list.is_array()) return items;
    for (const auto& entry : list) {
        if (!entry.is_object() || !entry.contains("itemName") || !entry["itemName"].is_string()) continue;
        const bool counted = entry.contains("quantity") && entry["quantity"].is_number_integer();
        items.push_back({entry["itemName"].get<std::string>(), counted ? entry["quantity"].get<int>() : -1});
    }
    return items;
}

std::set<std::string> CanBeBought(const std::vector<ShopItem>& items, const ItemLookup& props) {
    std::set<std::string> seen, sold;
    for (const auto& item : items)
        if (seen.insert(item.itemName).second && item.quantity != 0 && props(item.itemName).buyPrice > 0) sold.insert(item.itemName);
    return sold;
}

std::set<std::string> CanBeBought(const std::vector<ShopItem>& items) { return CanBeBought(items, ItemDatabase::GetProperties); }

ShopData LoadShop(const std::string& relativePath) {
    std::ifstream f(ResourcePaths::Root() + "/" + relativePath);
    if (!f.is_open()) return {};
    nlohmann::json j;
    f >> j;
    ShopData shop;
    shop.shopName = j.value("shopName", "Shop");
    for (auto& item : j["items"]) {
        shop.items.push_back({
            item["itemName"].get<std::string>(),
            item.value("quantity", -1)
        });
    }
    return shop;
}