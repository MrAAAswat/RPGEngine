#include "ActionRegistry.hpp"
#include "GameFlags.hpp"
#include "NpcActions.hpp"
#include "TestHelpers.hpp"

class ActionRegistryTest : public GameDataTest {
protected:
    void SetUp() override {
        GameDataTest::SetUp();
        GameFlags::Flags.clear();
        player.SetMoney(0);
        RegisterEngineActions(registry, screen);
        NpcActions::RegisterPokemonActions(registry, screen);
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

TEST_F(ActionRegistryTest, EveryOldNpcActionIsRegistered) {
    EXPECT_EQ(registry.Names(),
              (std::vector<std::string>{"BATTLE", "BUY_POKEMON", "CHECK_ITEM", "GIVE_ITEM", "HEAL",
                                        "SELECT_STARTER", "SHOP", "WARP"}));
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

// ---- Pokémon actions --------------------------------------------------------

TEST_F(ActionRegistryTest, HealRestoresThePartyAndSetsTheRespawnPoint) {
    auto p = MakePokemon("Pikachu", 10, {"Thunder Shock"});
    p->SetCurrentHP(1);
    player.AddPokemon(p);
    ActionArgs args;
    args.flag = "healed_once";
    Run("HEAL", args);
    EXPECT_EQ(p->GetCurrentHP(), p->GetMaxHP());
    EXPECT_EQ(screen.calls, (std::vector<std::string>{"SetRespawnPointHere"}));
    EXPECT_TRUE(game.Flag("healed_once"));
}

TEST_F(ActionRegistryTest, BattleStartsWithTheNpcsArguments) {
    ActionArgs args;
    args.party = {MakePokemon("Rattata", 3, {"Tackle"})};
    args.flag = "beat_joey";
    args.rewardMoney = 200;
    Run("BATTLE", args);
    EXPECT_EQ(screen.calls, (std::vector<std::string>{"StartTrainerBattle"}));
    EXPECT_EQ(screen.battleArgs.party.size(), 1u);
    EXPECT_EQ(screen.battleArgs.rewardMoney, 200);
    EXPECT_FALSE(game.Flag("beat_joey"));   // set when the battle is won, not before
}

TEST_F(ActionRegistryTest, SelectStarterOffersItOnlyBeforeOneIsChosen) {
    ActionArgs args;
    args.data = "Bulbasaur";
    Run("SELECT_STARTER", args);
    ASSERT_EQ(screen.calls, (std::vector<std::string>{"OfferStarter"}));
    ASSERT_NE(screen.starter, nullptr);
    EXPECT_EQ(screen.starter->GetName(), "Bulbasaur");

    screen.calls.clear();
    game.SetFlag("chosen_starter");
    Run("SELECT_STARTER", args);
    EXPECT_TRUE(screen.calls.empty());
}

TEST_F(ActionRegistryTest, SelectStarterIgnoresUnknownSpecies) {
    ActionArgs args;
    args.data = "Pikachu";
    Run("SELECT_STARTER", args);
    EXPECT_TRUE(screen.calls.empty());
}

TEST_F(ActionRegistryTest, BuyPokemonAnswersInDialogue) {
    auto result = Run("BUY_POKEMON");
    EXPECT_FALSE(result.dialogue.empty());   // e.g. "not enough money"
    EXPECT_TRUE(screen.calls.empty());
}

// ---- Content checks ---------------------------------------------------------

TEST_F(ActionRegistryTest, CheckNpcActionsNamesTheFileAndNpc) {
    const auto npcs = nlohmann::json::parse(R"({ "npcs": [
        { "id": 101, "action": "HEAL" },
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
