#include "ShopData.hpp"
#include "Character.hpp"
#include "GameContext.hpp"
#include "ItemDatabase.hpp"
#include "ResourcePaths.hpp"
#include <algorithm>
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

bool BuyItem(std::vector<ShopItem>& stock, const std::string& item, const ItemProperties& props, GameContext& game) {
    const auto it = std::find_if(stock.begin(), stock.end(), [&](const ShopItem& s) { return s.itemName == item; });
    if (it == stock.end() || it->quantity == 0 || props.buyPrice <= 0 || !game.Player().SpendMoney(props.buyPrice)) return false;
    if (it->quantity > 0) --it->quantity;
    game.GiveItem(item, props.category);
    return true;
}

bool SellItem(const std::string& item, const ItemProperties& props, GameContext& game) {
    if (props.sellPrice <= 0 || !game.TakeItem(item)) return false;
    game.Player().AddMoney(props.sellPrice);
    return true;
}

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