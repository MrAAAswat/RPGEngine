#pragma once
#include <functional>
#include <nlohmann/json_fwd.hpp>
#include <set>
#include <string>
#include <vector>

class GameContext;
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

// The player buys one of `item`, as `stock` has it: false, and nothing changes, if it can't be bought or costs too much.
bool BuyItem(std::vector<ShopItem>& stock, const std::string& item, const ItemProperties& props, GameContext& game);
// The player sells one; false if there is none, or nobody pays for it.
bool SellItem(const std::string& item, const ItemProperties& props, GameContext& game);

ShopData LoadShop(const std::string& relativePath);