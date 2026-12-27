// What a shop's page lists, and which row is picked.
#include "Map.hpp"   // ItemProperties
#include "ShopList.hpp"

#include <gtest/gtest.h>

namespace {

using Lines = std::vector<std::string>;

const ItemProperties& Props(const std::string& name) {
    const auto item = [](const char* text, int buy, int sell) {
        return ItemProperties{std::string(text) + ".png", text, ItemCategory::GENERAL, buy, sell};
    };
    static const std::map<std::string, ItemProperties> ITEMS{
        {"Lamp", item("Lamp", 100, 50)}, {"Oil", item("Oil", 20, 10)}, {"Rope", item("Rope", 30, 15)}, {"Letter", item("Letter", 0, 0)}};
    return ITEMS.at(name);
}

Lines Texts(const ShopList& list) {
    Lines texts;
    for (const auto& row : list.Rows()) texts.push_back(row.text);
    return texts;
}

}  // namespace

TEST(ShopListTest, ListsWhatCanBeBought) {
    ShopList list;
    list.Open({{"Lamp", 2}, {"Letter"}, {"Oil", 0}, {"Rope"}, {"Lamp", 7}}, {}, Props);   // no price, none left, named twice
    EXPECT_EQ(list.GetMode(), ShopList::Mode::BUY);
    EXPECT_EQ(Texts(list), (Lines{"Lamp   $100  x2", "Rope   $30"}));
    EXPECT_EQ(list.Rows()[0].item, "Lamp");
    EXPECT_EQ(list.Rows()[0].picture, "Lamp.png");
    EXPECT_EQ(list.Picked(), 0);
}

TEST(ShopListTest, ListsWhatCanBeSold) {
    ShopList list;
    list.Open({{"Lamp"}}, {{"Letter", 1}, {"Oil", 3}, {"Rope", 0}}, Props);
    list.Toggle();   // before anything was bought
    EXPECT_EQ(list.GetMode(), ShopList::Mode::SELL);
    EXPECT_EQ(Texts(list), Lines{"Oil   $10  x3"});
    list.Toggle();
    EXPECT_EQ(Texts(list), Lines{"Lamp   $100"});
}

TEST(ShopListTest, AnotherShopsGoodsNeverShow) {
    ShopList list;
    list.Open({{"Lamp"}, {"Oil"}}, {{"Oil", 1}}, Props);
    list.Move(1);
    list.Toggle();
    list.Open({{"Rope"}}, {}, Props);
    EXPECT_EQ(list.GetMode(), ShopList::Mode::BUY);
    EXPECT_EQ(list.Picked(), 0);
    EXPECT_EQ(Texts(list), Lines{"Rope   $30"});
    list.Toggle();
    EXPECT_EQ(Texts(list), Lines{});
    list.Toggle();
    EXPECT_EQ(Texts(list), Lines{"Rope   $30"});
}

TEST(ShopListTest, APageWithoutRowsSaysSo) {
    ShopList list;
    list.Open({{"Letter"}, {"Oil", 0}}, {}, Props);
    EXPECT_EQ(list.Picked(), -1);
    EXPECT_EQ(list.Empty(), "Nothing for sale.");
    list.Move(1);
    EXPECT_EQ(list.Picked(), -1);
    list.Toggle();
    EXPECT_EQ(list.Picked(), -1);
    EXPECT_EQ(list.Empty(), "You have nothing to sell.");
}

TEST(ShopListTest, MovingWraps) {
    ShopList list;
    list.Open({{"Lamp"}, {"Oil"}, {"Rope"}}, {}, Props);
    list.Move(-1);
    EXPECT_EQ(list.Picked(), 2);
    list.Move(1);
    EXPECT_EQ(list.Picked(), 0);
    list.Move(1);
    EXPECT_EQ(list.Picked(), 1);
}

TEST(ShopListTest, ASaleKeepsThePageAndTheRow) {
    ShopList list;
    list.Open({{"Lamp"}, {"Oil", 2}}, {{"Rope", 1}}, Props);
    list.Move(1);
    list.Update({{"Lamp"}, {"Oil", 1}}, {{"Oil", 1}, {"Rope", 1}});
    EXPECT_EQ(list.Picked(), 1);
    EXPECT_EQ(Texts(list), (Lines{"Lamp   $100", "Oil   $20  x1"}));
    list.Update({{"Lamp"}, {"Oil", 0}}, {{"Oil", 2}, {"Rope", 1}});   // the last one: the row above it
    EXPECT_EQ(list.Picked(), 0);

    list.Toggle();
    list.Move(1);
    list.Update({{"Lamp"}, {"Oil", 0}}, {{"Oil", 2}});
    EXPECT_EQ(list.GetMode(), ShopList::Mode::SELL);
    EXPECT_EQ(list.Picked(), 0);
    EXPECT_EQ(Texts(list), Lines{"Oil   $10  x2"});
    list.Update({{"Lamp"}, {"Oil", 0}}, {});   // the bag is empty, and filled again
    EXPECT_EQ(list.Picked(), -1);
    list.Update({{"Lamp"}, {"Oil", 0}}, {{"Lamp", 1}});
    EXPECT_EQ(list.Picked(), 0);
}
