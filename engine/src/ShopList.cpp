#include "ShopList.hpp"

#include "Map.hpp"   // ItemProperties

#include <algorithm>
#include <set>
#include <utility>

void ShopList::Open(std::vector<ShopItem> stock, std::map<std::string, int> bag, Props props) {
    m_Stock = std::move(stock);
    m_Bag = std::move(bag);
    m_Props = std::move(props);
    m_Mode = Mode::BUY;
    m_Picked = 0;
    MakeRows();
}

void ShopList::Update(std::vector<ShopItem> stock, std::map<std::string, int> bag) {
    m_Stock = std::move(stock);
    m_Bag = std::move(bag);
    MakeRows();
    m_Picked = std::clamp(m_Picked, 0, std::max(0, static_cast<int>(m_Rows.size()) - 1));
}

void ShopList::Toggle() {
    m_Mode = m_Mode == Mode::BUY ? Mode::SELL : Mode::BUY;
    m_Picked = 0;
    MakeRows();
}

void ShopList::Move(int by) {
    const int rows = static_cast<int>(m_Rows.size());
    if (rows > 0) m_Picked = ((m_Picked + by) % rows + rows) % rows;
}

std::string ShopList::Empty() const { return m_Mode == Mode::BUY ? "Nothing for sale." : "You have nothing to sell."; }

void ShopList::MakeRows() {
    m_Rows.clear();
    const auto add = [&](const std::string& item, int price, int count) {   // count < 0: any number
        const ItemProperties& props = m_Props(item);
        m_Rows.push_back({props.name + "   $" + std::to_string(price) + (count < 0 ? "" : "  x" + std::to_string(count)), item,
                          props.shopTexturePath});
    };
    if (m_Mode == Mode::BUY) {
        std::set<std::string> sold = CanBeBought(m_Stock, m_Props);
        for (const auto& entry : m_Stock)
            if (sold.erase(entry.itemName)) add(entry.itemName, m_Props(entry.itemName).buyPrice, entry.quantity);
        return;
    }
    for (const auto& [item, count] : m_Bag)
        if (count > 0 && m_Props(item).sellPrice > 0) add(item, m_Props(item).sellPrice, count);
}
