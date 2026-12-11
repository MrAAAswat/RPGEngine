#include "ItemDatabase.hpp"
#include "NpcActions.hpp"
#include "ResourcePaths.hpp"
#include "TestHelpers.hpp"

namespace {

std::string Joined(const std::vector<std::string>& lines) {
    std::string out;
    for (const auto& l : lines) out += l + "\n";
    return out;
}

}  // namespace

class NpcActionsTest : public GameDataTest {
protected:
    void SetUp() override {
        GameDataTest::SetUp();
        player.SetMoney(0);   // a new Character starts with 3000
        static bool itemsLoaded = false;
        if (!itemsLoaded) {
            ItemDatabase::Load(ResourcePath("/data/items.json"));
            itemsLoaded = true;
        }
    }
    TestCharacter player;
};

// ---- Starters, warps, healing ------------------------------------------------

TEST_F(NpcActionsTest, StartersAreLevel5FromPokemonJson) {
    for (const char* species : {"Bulbasaur", "Charmander", "Squirtle"}) {
        auto p = NpcActions::CreateStarter(species);
        ASSERT_NE(p, nullptr) << species;
        EXPECT_EQ(p->GetName(), species);
        EXPECT_EQ(p->GetLevel(), 5);
        EXPECT_FALSE(p->GetMoves().empty()) << species;
    }
}

TEST_F(NpcActionsTest, GengarStarterKnowsItsTwoMoves) {
    auto p = NpcActions::CreateStarter("Gengar");
    ASSERT_NE(p, nullptr);
    EXPECT_EQ(p->GetLevel(), 30);
    EXPECT_EQ(p->GetMoves(), (std::vector<std::string>{"Thunderbolt", "Flamethrower"}));
}

TEST_F(NpcActionsTest, OtherSpeciesAreNotStarters) {
    EXPECT_EQ(NpcActions::CreateStarter("Pikachu"), nullptr);
    EXPECT_EQ(NpcActions::CreateStarter(""), nullptr);
}

TEST_F(NpcActionsTest, ParseWarpReadsMapAndPosition) {
    auto w = NpcActions::ParseWarp("Lab 4 7");
    ASSERT_TRUE(w.has_value());
    EXPECT_EQ(w->mapFile, "Lab");
    EXPECT_EQ(w->x, 4);
    EXPECT_EQ(w->y, 7);
    EXPECT_FALSE(NpcActions::ParseWarp("Lab 4").has_value());
    EXPECT_FALSE(NpcActions::ParseWarp("").has_value());
}

TEST_F(NpcActionsTest, HealRestoresHpPpAndStatus) {
    auto p = MakePokemon("Pidgey", 10, {"Tackle"});
    p->SetCurrentHP(1);
    p->UseMovePP(0);
    p->SetStatus(StatusCondition::POISON);
    player.AddPokemon(p);
    NpcActions::HealParty(player);
    EXPECT_EQ(p->GetCurrentHP(), p->GetMaxHP());
    EXPECT_EQ(p->GetMovePP(0), p->GetMoveMaxPP(0));
    EXPECT_EQ(p->GetStatus(), StatusCondition::NONE);
}

// ---- Buying Pokemon ---------------------------------------------------------

TEST_F(NpcActionsTest, BuyingNeedsAGoodEnoughBall) {
    player.AddMoney(5000);
    player.AddItem("Pokeball", ItemCategory::POKEBALLS, 3);
    auto said = NpcActions::BuyPokemon(player);
    EXPECT_EQ(said.front(), "Go get the right ball!") << Joined(said);
    EXPECT_EQ(player.GetMoney(), 5000);
    EXPECT_TRUE(player.GetParty().empty());
}

TEST_F(NpcActionsTest, BuyingNeedsEnoughMoney) {
    player.AddItem("Greatball", ItemCategory::POKEBALLS, 1);
    auto said = NpcActions::BuyPokemon(player);
    EXPECT_EQ(said.front(), "You don't have enough money!") << Joined(said);
    EXPECT_EQ(player.GetItemCount("Greatball"), 1);
}

TEST_F(NpcActionsTest, BuyingGengarUsesTheWeakestGoodBall) {
    player.AddMoney(3500);
    player.AddItem("Ultraball", ItemCategory::POKEBALLS, 1);
    player.AddItem("Greatball", ItemCategory::POKEBALLS, 1);
    player.AddItem("Pokeball", ItemCategory::POKEBALLS, 1);

    auto said = NpcActions::BuyPokemon(player);
    EXPECT_EQ(said.front(), "Transaction complete!") << Joined(said);
    ASSERT_EQ(player.GetParty().size(), 1u);
    const auto& gengar = player.GetParty()[0];
    EXPECT_EQ(gengar->GetName(), "Gengar");
    EXPECT_EQ(gengar->GetLevel(), 50);
    EXPECT_EQ(gengar->GetCaughtBall(), "Greatball");
    EXPECT_EQ(player.GetMoney(), 500);
    EXPECT_EQ(player.GetItemCount("Greatball"), 0);
    EXPECT_EQ(player.GetItemCount("Ultraball"), 1);
    EXPECT_EQ(player.GetItemCount("Pokeball"), 1);
}

TEST_F(NpcActionsTest, CharizardComesAfterGengarAndNeedsAMasterBall) {
    player.AddPokemon(MakePokemon("Gengar", 50, {"Lick"}));
    player.AddMoney(20000);
    player.AddItem("Ultraball", ItemCategory::POKEBALLS, 1);
    EXPECT_EQ(NpcActions::BuyPokemon(player).front(), "Go get the right ball!");

    player.AddItem("Masterball", ItemCategory::POKEBALLS, 1);
    auto said = NpcActions::BuyPokemon(player);
    ASSERT_EQ(said.size(), 2u);
    EXPECT_EQ(said[1], "Received Charizard! It was placed in your party.");
    EXPECT_EQ(player.GetParty().back()->GetName(), "Charizard");

    EXPECT_EQ(NpcActions::BuyPokemon(player),
              std::vector<std::string>{"I have no more powerful Pokemon to sell."});
}

TEST_F(NpcActionsTest, AFullPartySendsThePurchaseToThePC) {
    for (int i = 0; i < 6; ++i) player.AddPokemon(MakePokemon("Rattata", 5, {"Tackle"}));
    player.AddMoney(3000);
    player.AddItem("Greatball", ItemCategory::POKEBALLS, 1);
    auto said = NpcActions::BuyPokemon(player);
    ASSERT_EQ(said.size(), 2u);
    EXPECT_EQ(said[1], "Your party is full, so Gengar was sent to the PC.");
    EXPECT_EQ(player.GetParty().size(), 6u);
    ASSERT_EQ(player.GetPCBox().size(), 1u);
    EXPECT_EQ(player.GetPCBox()[0]->GetName(), "Gengar");
}

TEST_F(NpcActionsTest, BallRanks) {
    EXPECT_LT(NpcActions::BallRank("Pokeball"), NpcActions::BallRank("Greatball"));
    EXPECT_LT(NpcActions::BallRank("Greatball"), NpcActions::BallRank("Ultraball"));
    EXPECT_LT(NpcActions::BallRank("Ultraball"), NpcActions::BallRank("Masterball"));
    EXPECT_EQ(NpcActions::BallRank("Potion"), 0);
}
