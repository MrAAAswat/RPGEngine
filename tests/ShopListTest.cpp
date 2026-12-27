// What a shop's page lists, which row is picked, and what a sale does.
#include "GameContext.hpp"
#include "Map.hpp"   // ItemProperties
#include "MapFixture.hpp"
#include "ShopList.hpp"
#include "TestHelpers.hpp"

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

// Without a shopTexture there is no picture to show, not one that can't be found.
TEST(ShopListTest, AnItemWithoutAPictureHasNone) {
    Fixture f;
    f.Data("plain.json", R"({"items": [{"name": "Plain", "buyPrice": 5}, {"name": "Bare", "buyPrice": 5, "shopTexture": ""},
                                       {"name": "Drawn", "buyPrice": 5, "shopTexture": "Drawn.png"}]})");
    ItemDatabase::Load(f.Root() + "/data/plain.json");
    ShopList list;
    list.Open({{"Plain"}, {"Bare"}, {"Drawn"}}, {}, ItemDatabase::GetProperties);
    ASSERT_EQ(list.Rows().size(), 3u);
    EXPECT_EQ(list.Rows()[0].picture, "");
    EXPECT_EQ(list.Rows()[1].picture, "");
    EXPECT_NE(list.Rows()[2].picture.find("items/Drawn.png"), std::string::npos);
}

// Buying gives a thing as everything else does: with ItemObtained, one for each.
TEST(ShopSaleTest, BuyingGivesTheItemWithItsEvent) {
    TestCharacter player;
    player.SetMoney(250);
    GameContext game(player);
    std::vector<ShopItem> stock{{"Lamp", 2}, {"Letter"}, {"Oil", 0}, {"Rope"}};
    EXPECT_TRUE(BuyItem(stock, "Lamp", Props("Lamp"), game));
    EXPECT_TRUE(BuyItem(stock, "Lamp", Props("Lamp"), game));
    EXPECT_EQ(stock[0].quantity, 0);
    EXPECT_EQ(game.ItemCount("Lamp"), 2);
    EXPECT_EQ(game.Money(), 50);
    const auto events = game.TakeEvents();
    ASSERT_EQ(events.size(), 2u);
    for (const auto& event : events) {
        EXPECT_EQ(event.type, "ItemObtained");
        EXPECT_EQ(event.fields, (std::map<std::string, std::string>{{"item", "Lamp"}, {"count", "1"}}));
    }
    EXPECT_TRUE(BuyItem(stock, "Rope", Props("Rope"), game));
    EXPECT_EQ(stock[3].quantity, -1);   // any number of them
    game.TakeEvents();

    // None left, no price, not enough money, not sold here: nothing changes.
    for (const char* item : {"Lamp", "Letter", "Oil", "Rope"}) EXPECT_FALSE(BuyItem(stock, item, Props(item), game)) << item;
    stock.clear();
    player.SetMoney(1000);
    EXPECT_FALSE(BuyItem(stock, "Rope", Props("Rope"), game));
    EXPECT_EQ(game.Money(), 1000);
    EXPECT_FALSE(game.HasEvents());
}

TEST(ShopSaleTest, SellingTakesTheItem) {
    TestCharacter player;
    player.SetMoney(0);
    player.AddItem("Oil", ItemCategory::GENERAL, 1);
    player.AddItem("Letter", ItemCategory::GENERAL, 1);
    GameContext game(player);
    EXPECT_TRUE(SellItem("Oil", Props("Oil"), game));
    EXPECT_EQ(game.Money(), 10);
    EXPECT_EQ(game.ItemCount("Oil"), 0);
    EXPECT_FALSE(SellItem("Oil", Props("Oil"), game));         // none left
    EXPECT_FALSE(SellItem("Letter", Props("Letter"), game));   // no price
    EXPECT_EQ(game.ItemCount("Letter"), 1);
    EXPECT_EQ(game.Money(), 10);
}
