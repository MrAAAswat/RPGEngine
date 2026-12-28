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
                 ("rpgengine_save_test_" + std::string(
                      ::testing::UnitTest::GetInstance()->current_test_info()->name()) + ".json");
        fs::remove(m_Path);
        GameFlags::Flags.clear();
    }
    void TearDown() override {
        std::error_code ignored;
        fs::remove_all(m_Path.string() + ".tmp", ignored);
        fs::remove(SaveSystem::CorruptCopyPath(m_Path.string()), ignored);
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
    state.inventory["Lamp"] = InventoryData{3, ItemCategory::GENERAL};
    state.inventory["StudentCard"] = InventoryData{1, ItemCategory::KEY_ITEMS};
    state.lootedItems.insert(ResourcePaths::Root() + "/maps/level_5_5");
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
    EXPECT_EQ(loaded.inventory["Lamp"].quantity, 3);
    EXPECT_EQ(loaded.inventory["Lamp"].category, ItemCategory::GENERAL);
    EXPECT_EQ(loaded.inventory["StudentCard"].category, ItemCategory::KEY_ITEMS);
    EXPECT_EQ(loaded.lootedItems, state.lootedItems);
    EXPECT_TRUE(GameFlags::Get("got_starter"));
}

// A user whose Windows name has letters outside the system's code page (the manifest: rpgengine_utf8).
TEST_F(SaveSystemTest, SavesInAFolderWithAnyLetters) {
    const fs::path folder = fs::temp_directory_path() / fs::u8path("Caf\xC3\xA9 \xE4\xB8\xAD\xE6\x96\x87");
    fs::create_directories(folder);
    const std::string path = (folder / "save.json").u8string();
    SaveSystem::GameState state, loaded;
    state.money = 7;
    ASSERT_TRUE(SaveSystem::SaveGame(state, path));
    EXPECT_TRUE(fs::exists(folder / "save.json"));   // there, not in a folder with other letters
    ASSERT_TRUE(SaveSystem::LoadGame(loaded, path));
    EXPECT_EQ(loaded.money, 7);
    fs::remove_all(folder);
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
        "{ \"inventory\": [1, 2] }",                     // wrong shape
        "{ \"version\": 3, \"inventory\": { \"Key\": { \"quantity\": 1, \"category\": 7 } } }",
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

TEST_F(SaveSystemTest, PokemonSavesLoseTheirPokemonDataAndKeepTheRest) {
    // A version 2 save from the Pokémon game (tag pokemon-final).
    WriteRaw(R"({ "version": 2, "mapPath": "maps/level", "gridX": 4, "money": 900,
                  "lastHealMapPath": "maps/PokeCenter", "lastHealX": 1, "lastHealY": 2,
                  "flags": { "chosen_starter": true },
                  "party": [ { "name": "Pikachu", "level": 12, "moves": [ "Thunder Shock" ] } ],
                  "pcBox": [ { "name": "Rattata", "level": 3 } ],
                  "inventory": {
                      "Potion":      { "quantity": 3, "category": 0 },
                      "Rare Candy":  { "quantity": 1, "category": 0 },
                      "Pokeball":    { "quantity": 5, "category": 1 },
                      "Greatball":   { "quantity": 2, "category": 1 },
                      "StudentCard": { "quantity": 1, "category": 2 },
                      "Lamp":        { "quantity": 2, "category": 0 } } })");
    SaveSystem::GameState loaded;
    ASSERT_TRUE(SaveSystem::LoadGame(loaded, m_Path.string()));

    EXPECT_EQ(loaded.gridX, 4);
    EXPECT_EQ(loaded.money, 900);
    EXPECT_TRUE(GameFlags::Get("chosen_starter"));
    ASSERT_EQ(loaded.inventory.size(), 2u);
    EXPECT_EQ(loaded.inventory["StudentCard"].category, ItemCategory::KEY_ITEMS);
    EXPECT_EQ(loaded.inventory["Lamp"].quantity, 2);
    EXPECT_EQ(loaded.inventory["Lamp"].category, ItemCategory::GENERAL);
}

TEST_F(SaveSystemTest, MigrationDropsThePokemonFields) {
    json j = json::parse(R"({ "party": [], "pcBox": [], "lastHealMapPath": "x",
                              "lastHealX": 1, "lastHealY": 2, "money": 5 })");
    EXPECT_EQ(SaveSystem::MigrateSave(j), 1);
    for (const char* key : {"party", "pcBox", "lastHealMapPath", "lastHealX", "lastHealY"})
        EXPECT_FALSE(j.contains(key)) << key;
    EXPECT_EQ(j["money"], 5);
}

TEST_F(SaveSystemTest, MigratingAnOldSaveThenSavingWritesTheCurrentVersion) {
    WriteRaw(R"({ "mapPath": "maps/level",
                  "inventory": { "StudentCard": { "quantity": 1, "category": 2 } } })");
    SaveSystem::GameState loaded;
    ASSERT_TRUE(SaveSystem::LoadGame(loaded, m_Path.string()));
    SaveSystem::SaveGame(loaded, m_Path.string());

    std::ifstream in(m_Path);
    json j;
    in >> j;
    EXPECT_EQ(j.value("version", 0), SaveSystem::SAVE_VERSION);
    EXPECT_EQ(j["inventory"]["StudentCard"]["category"], 1);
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

// ---- Writing safely and keeping corrupt saves ------------------------------

namespace {
std::string ReadAll(const fs::path& path) {
    std::ifstream f(path, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}
}  // namespace

TEST_F(SaveSystemTest, SavingReplacesTheOldSaveAndLeavesNoTempFile) {
    SaveSystem::GameState state;
    state.money = 1;
    ASSERT_TRUE(SaveSystem::SaveGame(state, m_Path.string()));
    state.money = 2;
    ASSERT_TRUE(SaveSystem::SaveGame(state, m_Path.string()));   // over an existing file
    EXPECT_FALSE(fs::exists(m_Path.string() + ".tmp"));
    SaveSystem::GameState loaded;
    ASSERT_TRUE(SaveSystem::LoadGame(loaded, m_Path.string()));
    EXPECT_EQ(loaded.money, 2);
}

TEST_F(SaveSystemTest, AFailedSaveLeavesTheOldSaveIntact) {
    SaveSystem::GameState state;
    state.money = 1;
    ASSERT_TRUE(SaveSystem::SaveGame(state, m_Path.string()));
    const std::string before = ReadAll(m_Path);

    fs::create_directory(m_Path.string() + ".tmp");   // the temp file can't be written
    state.money = 2;
    EXPECT_FALSE(SaveSystem::SaveGame(state, m_Path.string()));
    EXPECT_EQ(ReadAll(m_Path), before);
}

TEST_F(SaveSystemTest, ACorruptSaveIsKeptAsACopy) {
    WriteRaw("{ \"gridX\": ");
    SaveSystem::GameState loaded;
    EXPECT_FALSE(SaveSystem::LoadGame(loaded, m_Path.string()));
    const fs::path copy = fs::u8path(SaveSystem::CorruptCopyPath(m_Path.string()));
    EXPECT_EQ(copy.filename().u8string(), m_Path.stem().u8string() + ".corrupt.json");
    EXPECT_EQ(ReadAll(copy), "{ \"gridX\": ");
    EXPECT_TRUE(fs::exists(m_Path));   // the slot itself is left alone

    fs::remove(copy);
    WriteRaw("{ \"version\": 99 }");   // newer, not corrupt: no copy
    EXPECT_FALSE(SaveSystem::LoadGame(loaded, m_Path.string()));
    EXPECT_FALSE(fs::exists(copy));
}
