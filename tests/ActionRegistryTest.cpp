#include "ActionRegistry.hpp"
#include "GameFlags.hpp"
#include "TestHelpers.hpp"

class ActionRegistryTest : public GameDataTest {
protected:
    void SetUp() override {
        GameDataTest::SetUp();
        GameFlags::Flags.clear();
        player.SetMoney(0);
        RegisterEngineActions(registry, screen);
    }
    void TearDown() override { GameFlags::Flags.clear(); }

    ActionResult Run(const std::string& name, const ActionArgs& args = {}) {
        auto result = registry.Run(name, game, args);
        EXPECT_TRUE(result.has_value()) << name << " is not registered";
        return result.value_or(ActionResult{});
    }

    TestCharacter player;
    GameContext game{player};
    RecordingScreen screen;
    ActionRegistry registry;
};

// ---- The registry itself ----------------------------------------------------

TEST_F(ActionRegistryTest, EngineActionsAreRegistered) {
    EXPECT_EQ(registry.Names(),
              (std::vector<std::string>{"CHECK_ITEM", "GIVE_ITEM", "SET_FLAG", "SHOP", "WARP"}));
}

TEST_F(ActionRegistryTest, UnknownActionsDontRun) {
    EXPECT_FALSE(registry.Has("HEALL"));
    EXPECT_FALSE(registry.Run("HEALL", game, {}).has_value());
}

TEST_F(ActionRegistryTest, RegisteringANameAgainReplacesTheHandler) {
    ActionRegistry r;
    r.Register("PING", [](GameContext&, const ActionArgs&) { return ActionResult{{"one"}}; });
    r.Register("PING", [](GameContext&, const ActionArgs&) { return ActionResult{{"two"}}; });
    auto result = r.Run("PING", game, {});
    ASSERT_TRUE(result.has_value());
    EXPECT_EQ(result->dialogue, (std::vector<std::string>{"two"}));
}

TEST_F(ActionRegistryTest, NoneMeansNoAction) {
    EXPECT_EQ(NormalizeActionName("NONE"), "");
    EXPECT_EQ(NormalizeActionName(""), "");
    EXPECT_EQ(NormalizeActionName("HEAL"), "HEAL");
}

// ---- Engine actions ---------------------------------------------------------

TEST_F(ActionRegistryTest, GiveItemGivesOneAndSetsTheFlag) {
    ActionArgs args;
    args.data = "StudentCard";
    args.category = ItemCategory::KEY_ITEMS;
    args.flag = "got_card";
    Run("GIVE_ITEM", args);
    EXPECT_EQ(game.ItemCount("StudentCard"), 1);
    EXPECT_EQ(player.GetInventory()["StudentCard"].category, ItemCategory::KEY_ITEMS);
    EXPECT_TRUE(game.Flag("got_card"));
    EXPECT_TRUE(screen.calls.empty());
}

TEST_F(ActionRegistryTest, GiveItemWithAFlagGivesOnlyOnce) {
    ActionArgs args;
    args.data = "StudentCard";
    args.category = ItemCategory::KEY_ITEMS;
    args.flag = "met_ta1";
    Run("GIVE_ITEM", args);
    Run("GIVE_ITEM", args);
    EXPECT_EQ(game.ItemCount("StudentCard"), 1);

    args.flag.clear();   // without a flag: every time
    Run("GIVE_ITEM", args);
    EXPECT_EQ(game.ItemCount("StudentCard"), 2);
}

TEST_F(ActionRegistryTest, SetFlagSetsTheNpcsFlag) {
    ActionArgs args;
    args.flag = "fight_grunt";
    Run("SET_FLAG", args);
    EXPECT_TRUE(game.Flag("fight_grunt"));
    EXPECT_TRUE(screen.calls.empty());

    Run("SET_FLAG");   // no flag: nothing (logged)
    EXPECT_EQ(GameFlags::Flags.size(), 1u);
}

TEST_F(ActionRegistryTest, CheckItemSetsTheFlagOnlyIfThePlayerHasTheItem) {
    ActionArgs args;
    args.data = "StudentCard";
    args.flag = "showed_card";
    Run("CHECK_ITEM", args);
    EXPECT_FALSE(game.Flag("showed_card"));

    game.GiveItem("StudentCard", ItemCategory::KEY_ITEMS);
    Run("CHECK_ITEM", args);
    EXPECT_TRUE(game.Flag("showed_card"));
    EXPECT_EQ(game.ItemCount("StudentCard"), 1);   // only checked, not taken
}

TEST_F(ActionRegistryTest, ShopOpensWithTheNpcsItems) {
    ActionArgs args;
    ShopItem potion;
    potion.itemName = "Potion";
    args.shopItems = {potion};
    Run("SHOP", args);
    EXPECT_EQ(screen.calls, (std::vector<std::string>{"OpenShop"}));
    ASSERT_EQ(screen.shopItems.size(), 1u);
    EXPECT_EQ(screen.shopItems[0].itemName, "Potion");
}

TEST_F(ActionRegistryTest, ShopWithoutItemsDoesntOpen) {
    Run("SHOP");
    EXPECT_TRUE(screen.calls.empty());
}

TEST_F(ActionRegistryTest, WarpGoesToTheParsedTarget) {
    ActionArgs args;
    args.data = "Lab 4 7";
    Run("WARP", args);
    EXPECT_EQ(screen.calls, (std::vector<std::string>{"Warp Lab 4 7"}));

    screen.calls.clear();
    args.data = "Lab 4";   // malformed: logged, no warp
    Run("WARP", args);
    EXPECT_TRUE(screen.calls.empty());
}

// ---- Content checks ---------------------------------------------------------

TEST_F(ActionRegistryTest, CheckNpcActionsNamesTheFileAndNpc) {
    const auto npcs = nlohmann::json::parse(R"({ "npcs": [
        { "id": 101, "action": "WARP" },
        { "id": 102, "action": "NONE" },
        { "id": 103 },
        { "id": 104, "action": "HEALL" },
        { "id": 105, "action": 7 } ] })");
    EXPECT_EQ(CheckNpcActions(npcs, registry),
              (std::vector<std::string>{R"(npcs.json: NPC 104: unknown action "HEALL")",
                                        R"(npcs.json: NPC 105: "action" must be a string)"}));
}

TEST_F(ActionRegistryTest, CheckNpcActionsReportsAMissingNpcList) {
    EXPECT_EQ(CheckNpcActions(nlohmann::json::object(), registry, "x.json"),
              (std::vector<std::string>{R"(x.json: missing the top-level "npcs" array)"}));
}
