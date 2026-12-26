#pragma once
#include <nlohmann/json_fwd.hpp>
#include <set>
#include <string>
#include <vector>

struct ShopItem {
    std::string itemName;
    int quantity = -1;   // -1 = unlimited
};

struct ShopData {
    std::string shopName;
    std::vector<ShopItem> items;
};

// The argument of the effect `shop`; entries that aren't one are left out.
std::vector<ShopItem> ReadShopItems(const nlohmann::json& list);
// What can be bought there: the shop screen goes by an item's first entry, and sells nothing of which there are 0.
std::set<std::string> CanBeBought(const std::vector<ShopItem>& items);

ShopData LoadShop(const std::string& relativePath);