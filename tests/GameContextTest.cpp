#include "GameContext.hpp"
#include "GameFlags.hpp"
#include "TestHelpers.hpp"

namespace {

// A module that remembers a list of strings, like the planned Casebook.
class NotesModule : public GameModule {
public:
    std::vector<std::string> notes;
    std::string SaveKey() const override { return "notes"; }
    nlohmann::json Save() const override { return notes; }
    void Load(const nlohmann::json& data) override {
        notes = data.get<std::vector<std::string>>();
    }
    void Reset() override { notes.clear(); }
};

class CounterModule : public GameModule {
public:
    int value = 0;
    std::string SaveKey() const override { return "counter"; }
    nlohmann::json Save() const override { return value; }
    void Load(const nlohmann::json& data) override { value = data.get<int>(); }
    void Reset() override { value = 0; }
};

} // namespace

class GameContextTest : public ::testing::Test {
protected:
    void SetUp() override {
        GameFlags::Flags.clear();
        player.SetMoney(500);
    }
    void TearDown() override { GameFlags::Flags.clear(); }

    TestCharacter player;
    GameContext game{player};
};

TEST_F(GameContextTest, FlagsUseTheSharedStoryFlags) {
    EXPECT_FALSE(game.Flag("met_ta1"));
    game.SetFlag("met_ta1");
    EXPECT_TRUE(game.Flag("met_ta1"));
    EXPECT_TRUE(GameFlags::Get("met_ta1"));   // old code sees the same flag

    GameFlags::Set("door_open", true);
    EXPECT_TRUE(game.Flag("door_open"));

    game.SetFlag("met_ta1", false);
    EXPECT_FALSE(game.Flag("met_ta1"));
    game.ClearFlags();
    EXPECT_FALSE(game.Flag("door_open"));
}

TEST_F(GameContextTest, RestoredFlagsSendNoEventsAndAGuardPutsThemBack) {
    game.SetFlag("before");
    game.TakeEvents();
    {
        FlagsGuard guard(game);
        game.RestoreFlags({{"other", true}, {"off", false}});
        EXPECT_FALSE(game.Flag("before"));   // every flag is replaced
        EXPECT_TRUE(game.Flag("other"));
        EXPECT_FALSE(game.HasEvents());      // and nothing hears of it
        game.SetFlag("during");
    }
    EXPECT_TRUE(game.Flag("before"));
    EXPECT_FALSE(game.Flag("other"));
    EXPECT_FALSE(game.Flag("during"));
}

TEST_F(GameContextTest, ItemsAndMoneyAreThePlayers) {
    game.GiveItem("Key", ItemCategory::KEY_ITEMS, 2);
    EXPECT_EQ(game.ItemCount("Key"), 2);
    EXPECT_EQ(player.GetItemCount("Key"), 2);
    EXPECT_EQ(game.Money(), 500);
    EXPECT_EQ(&game.Player(), &player);
}

TEST_F(GameContextTest, TakeItemFailsWithoutChangingAnythingIfThereAreTooFew) {
    game.GiveItem("Letter", ItemCategory::KEY_ITEMS, 1);
    EXPECT_FALSE(game.TakeItem("Letter", 2));
    EXPECT_EQ(game.ItemCount("Letter"), 1);
    EXPECT_TRUE(game.TakeItem("Letter"));
    EXPECT_EQ(game.ItemCount("Letter"), 0);
    EXPECT_FALSE(game.TakeItem("Letter"));
    EXPECT_FALSE(game.TakeItem("Nothing"));
}

TEST_F(GameContextTest, ModulesAreFoundByType) {
    EXPECT_EQ(game.GetModule<NotesModule>(), nullptr);
    auto& notes = game.AddModule(std::make_unique<NotesModule>());
    game.AddModule(std::make_unique<CounterModule>());
    EXPECT_EQ(game.GetModule<NotesModule>(), &notes);
    ASSERT_NE(game.GetModule<CounterModule>(), nullptr);
}

TEST_F(GameContextTest, ModuleStateRoundTripsThroughSaveSections) {
    auto& notes = game.AddModule(std::make_unique<NotesModule>());
    auto& counter = game.AddModule(std::make_unique<CounterModule>());
    notes.notes = {"torn_letter", "muddy_boots"};
    counter.value = 7;

    const auto sections = game.SaveModules();
    ASSERT_EQ(sections.size(), 2u);

    game.ResetModules();
    EXPECT_TRUE(notes.notes.empty());
    EXPECT_EQ(counter.value, 0);

    EXPECT_TRUE(game.LoadModules(sections));
    EXPECT_EQ(notes.notes, (std::vector<std::string>{"torn_letter", "muddy_boots"}));
    EXPECT_EQ(counter.value, 7);
}

TEST_F(GameContextTest, LoadingResetsModulesMissingFromTheSave) {
    auto& counter = game.AddModule(std::make_unique<CounterModule>());
    counter.value = 3;
    EXPECT_TRUE(game.LoadModules({}));   // e.g. a save from before the module existed
    EXPECT_EQ(counter.value, 0);
}

TEST_F(GameContextTest, BadModuleDataResetsThatModuleOnly) {
    auto& notes = game.AddModule(std::make_unique<NotesModule>());
    auto& counter = game.AddModule(std::make_unique<CounterModule>());
    std::map<std::string, nlohmann::json> sections;
    sections["notes"] = "not a list";
    sections["counter"] = 4;
    sections["unknown"] = 1;   // no module: ignored

    EXPECT_FALSE(game.LoadModules(sections));
    EXPECT_TRUE(notes.notes.empty());
    EXPECT_EQ(counter.value, 4);
}

TEST_F(GameContextTest, AModuleWithTheSameSaveKeyReplacesTheOld) {
    game.AddModule(std::make_unique<CounterModule>()).value = 1;
    auto& second = game.AddModule(std::make_unique<CounterModule>());
    EXPECT_EQ(game.GetModule<CounterModule>(), &second);
    EXPECT_EQ(game.SaveModules().size(), 1u);
}
