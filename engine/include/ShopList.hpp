#pragma once
// What a shop's page lists and which row is picked; no drawing (ShopMenu draws it).
// Buying lists what the shop can sell now (CanBeBought), selling what is in the
// bag and has a sellPrice.
#include "ShopData.hpp"

#include <map>
#include <string>
#include <vector>

class ShopList {
public:
    enum class Mode { BUY, SELL };
    struct Row {
        std::string text, item, picture;
    };
    using Props = ItemLookup;

    // The page to buy from, on its first row. `bag`: how many of each item the player has.
    void Open(std::vector<ShopItem> stock, std::map<std::string, int> bag, Props props);
    // After a sale: the same page, the same row if there still is one, else the last.
    void Update(std::vector<ShopItem> stock, std::map<std::string, int> bag);
    void Toggle();       // the other page, on its first row
    void Move(int by);   // wraps; nothing without rows

    Mode GetMode() const { return m_Mode; }
    const std::vector<Row>& Rows() const { return m_Rows; }
    int Picked() const { return m_Rows.empty() ? -1 : m_Picked; }
    // What a page without rows says instead.
    std::string Empty() const;

private:
    void MakeRows();

    std::vector<ShopItem> m_Stock;
    std::map<std::string, int> m_Bag;
    Props m_Props;
    Mode m_Mode = Mode::BUY;
    std::vector<Row> m_Rows;
    int m_Picked = 0;
};
