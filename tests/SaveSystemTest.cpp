#include "ResourcePaths.hpp"
#include "SaveSystem.hpp"
#include "TestHelpers.hpp"
#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;

class SaveSystemTest : public GameDataTest {
protected:
    fs::path m_Path;

    void SetUp() override {
        GameDataTest::SetUp();
        m_Path = fs::temp_directory_path() /
                 ("pokemon_save_test_" + std::string(
                      ::testing::UnitTest::GetInstance()->current_test_info()->name()) + ".json");
        fs::remove(m_Path);
        GameFlags::Flags.clear();
    }
    void TearDown() override {
        fs::remove(m_Path);
        GameFlags::Flags.clear();
    }

    void WriteRaw(const std::string& text) {
        std::ofstream(m_Path) << text;
    }
};

TEST_F(SaveSystemTest, RoundTrip) {
    SaveSystem::GameState state;
    state.mapPath = ResourcePaths::Root() + "/maps/level";
    state.gridX = 4;
    state.gridY = 7;
    state.direction = 2;
    state.money = 1234;
    state.lastHealMapPath = ResourcePaths::Root() + "/maps/PokeCenter";
    state.lastHealX = 1;
    state.lastHealY = 2;
    state.inventory["Potion"] = InventoryData{};
    state.inventory["Potion"].quantity = 3;
    state.lootedItems.insert(ResourcePaths::Root() + "/maps/level_5_5");

    auto pika = MakePokemon("Pikachu", 12, {"Thunder Shock", "Growl"});
    pika->SetCurrentHP(10);
    pika->SetCurrentExp(42);
    pika->SetMovePP(0, 3);
    pika->SetStatus(StatusCondition::PARALYSIS);
    pika->SetHeldItem("Oran Berry");
    state.party.push_back(pika);
    state.pcBox.push_back(MakePokemon("Rattata", 3, {"Tackle"}));
    GameFlags::Set("got_starter", true);

    SaveSystem::SaveGame(state, m_Path.string());
    GameFlags::Flags.clear();

    SaveSystem::GameState loaded;
    ASSERT_TRUE(SaveSystem::LoadGame(loaded, m_Path.string()));

    EXPECT_EQ(loaded.mapPath, state.mapPath);
    EXPECT_EQ(loaded.gridX, 4);
    EXPECT_EQ(loaded.gridY, 7);
    EXPECT_EQ(loaded.direction, 2);
    EXPECT_EQ(loaded.money, 1234);
    EXPECT_EQ(loaded.lastHealMapPath, state.lastHealMapPath);
    EXPECT_EQ(loaded.lastHealX, 1);
    EXPECT_EQ(loaded.lastHealY, 2);
    EXPECT_EQ(loaded.inventory["Potion"].quantity, 3);
    EXPECT_EQ(loaded.lootedItems, state.lootedItems);
    EXPECT_TRUE(GameFlags::Get("got_starter"));

    ASSERT_EQ(loaded.party.size(), 1u);
    const Pokemon& p = *loaded.party[0];
    EXPECT_EQ(p.GetName(), "Pikachu");
    EXPECT_EQ(p.GetLevel(), 12);
    EXPECT_EQ(p.GetCurrentHP(), 10);
    EXPECT_EQ(p.GetCurrentExp(), 42);
    EXPECT_EQ(p.GetMoves(), (std::vector<std::string>{"Thunder Shock", "Growl"}));
    EXPECT_EQ(p.GetMovePP(0), 3);
    EXPECT_EQ(p.GetStatus(), StatusCondition::PARALYSIS);
    EXPECT_EQ(p.GetHeldItem(), "Oran Berry");

    ASSERT_EQ(loaded.pcBox.size(), 1u);
    EXPECT_EQ(loaded.pcBox[0]->GetName(), "Rattata");
}

TEST_F(SaveSystemTest, MissingFileReturnsFalse) {
    SaveSystem::GameState loaded;
    EXPECT_FALSE(SaveSystem::LoadGame(loaded, m_Path.string()));
}

TEST_F(SaveSystemTest, CorruptFilesAreRejectedWithoutSideEffects) {
    const char* corrupt[] = {
        "",                                              // empty
        "{ \"mapPath\": \"maps/level\", \"gridX\": ",    // truncated
        "not json at all",
        "[1, 2, 3]",                                     // not an object
        "{ \"gridX\": \"four\" }",                       // wrong type
        "{ \"party\": 5 }",                              // wrong shape
        "{ \"flags\": { \"a\": true }, \"inventory\": { \"Potion\": 3 } }",
    };
    for (const char* text : corrupt) {
        WriteRaw(text);
        SaveSystem::GameState loaded;
        loaded.money = 77;
        EXPECT_FALSE(SaveSystem::LoadGame(loaded, m_Path.string())) << text;
        EXPECT_EQ(loaded.money, 77) << "state changed for: " << text;
        EXPECT_TRUE(GameFlags::Flags.empty()) << "flags changed for: " << text;
    }
}

// ---- Versions and migrations ------------------------------------------------

TEST_F(SaveSystemTest, NewSavesAreWrittenAtTheCurrentVersion) {
    SaveSystem::GameState state;
    state.mapPath = ResourcePaths::Root() + "/maps/level";
    SaveSystem::SaveGame(state, m_Path.string());

    std::ifstream in(m_Path);
    json j;
    in >> j;
    EXPECT_EQ(j.value("version", 0), SaveSystem::SAVE_VERSION);
    EXPECT_TRUE(j.contains("modules"));
}

TEST_F(SaveSystemTest, SavesWithoutAVersionLoadAsVersion1) {
    WriteRaw(R"({ "mapPath": "maps/level", "gridX": 2, "gridY": 3, "money": 50,
                  "flags": { "got_starter": true } })");
    SaveSystem::GameState loaded;
    ASSERT_TRUE(SaveSystem::LoadGame(loaded, m_Path.string()));
    EXPECT_EQ(loaded.gridX, 2);
    EXPECT_EQ(loaded.money, 50);
    EXPECT_TRUE(loaded.modules.empty());
    EXPECT_TRUE(GameFlags::Get("got_starter"));
}

TEST_F(SaveSystemTest, Version1SwordDanceIsMigratedToSwordsDance) {
    // Old saves stored "Sword Dance" both as a plain name and as {name, pp}.
    WriteRaw(R"({ "mapPath": "maps/level",
                  "party": [ { "name": "Charmander", "level": 20,
                               "moves": [ { "name": "Sword Dance", "pp": 5 }, "Scratch" ] } ],
                  "pcBox": [ { "name": "Charmander", "level": 20, "moves": [ "Sword Dance" ] } ] })");
    SaveSystem::GameState loaded;
    ASSERT_TRUE(SaveSystem::LoadGame(loaded, m_Path.string()));

    ASSERT_EQ(loaded.party.size(), 1u);
    EXPECT_EQ(loaded.party[0]->GetMoves(), (std::vector<std::string>{"Swords Dance", "Scratch"}));
    EXPECT_EQ(loaded.party[0]->GetMovePP(0), 5);
    ASSERT_EQ(loaded.pcBox.size(), 1u);
    EXPECT_EQ(loaded.pcBox[0]->GetMoves(), (std::vector<std::string>{"Swords Dance"}));
}

TEST_F(SaveSystemTest, MigratingAVersion1SaveThenSavingWritesTheCurrentVersion) {
    WriteRaw(R"({ "mapPath": "maps/level", "party": [ { "name": "Charmander", "level": 20,
                  "moves": [ "Sword Dance" ] } ] })");
    SaveSystem::GameState loaded;
    ASSERT_TRUE(SaveSystem::LoadGame(loaded, m_Path.string()));
    SaveSystem::SaveGame(loaded, m_Path.string());

    std::ifstream in(m_Path);
    json j;
    in >> j;
    EXPECT_EQ(j.value("version", 0), SaveSystem::SAVE_VERSION);
    EXPECT_EQ(j["party"][0]["moves"][0]["name"], "Swords Dance");
}

TEST_F(SaveSystemTest, MigrateSaveReportsTheOriginalVersion) {
    json v1 = json::object();
    EXPECT_EQ(SaveSystem::MigrateSave(v1), 1);
    EXPECT_EQ(v1["version"], SaveSystem::SAVE_VERSION);

    json current = {{"version", SaveSystem::SAVE_VERSION}};
    EXPECT_EQ(SaveSystem::MigrateSave(current), SaveSystem::SAVE_VERSION);
}

TEST_F(SaveSystemTest, SavesFromANewerVersionAreRejectedWithoutSideEffects) {
    WriteRaw(R"({ "version": 999, "money": 5, "flags": { "a": true } })");
    SaveSystem::GameState loaded;
    loaded.money = 77;
    EXPECT_FALSE(SaveSystem::LoadGame(loaded, m_Path.string()));
    EXPECT_EQ(loaded.money, 77);
    EXPECT_TRUE(GameFlags::Flags.empty());
}

TEST_F(SaveSystemTest, ModuleSectionsRoundTrip) {
    SaveSystem::GameState state;
    state.mapPath = ResourcePaths::Root() + "/maps/level";
    state.modules["casebook"] = json::array({"torn_letter", "muddy_boots"});
    state.modules["counter"] = 3;
    SaveSystem::SaveGame(state, m_Path.string());

    SaveSystem::GameState loaded;
    ASSERT_TRUE(SaveSystem::LoadGame(loaded, m_Path.string()));
    EXPECT_EQ(loaded.modules, state.modules);
}
