#pragma once
#include <functional>
#include <nlohmann/json_fwd.hpp>
#include <set>
#include <string>
#include <vector>

struct ItemProperties;
// An item by name, as ItemDatabase::GetProperties finds it.
using ItemLookup = std::function<const ItemProperties&(const std::string&)>;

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
// What can be bought there: a shop goes by an item's first entry, and sells nothing of which there are 0
// and nothing without a buyPrice.
std::set<std::string> CanBeBought(const std::vector<ShopItem>& items, const ItemLookup& props);
std::set<std::string> CanBeBought(const std::vector<ShopItem>& items);   // with items.json's prices (ItemDatabase)

ShopData LoadShop(const std::string& relativePath);