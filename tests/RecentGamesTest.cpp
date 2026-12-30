// The start screen's list of games, and mending one's game.json.
#include "GameFile.hpp"
#include "GameMend.hpp"
#include "RecentGames.hpp"
#include "TestHelpers.hpp"

#include <chrono>
#include <filesystem>
#include <thread>
#include <fstream>

namespace fs = std::filesystem;

namespace {

class RecentGamesTest : public ::testing::Test {
protected:
    RecentGamesTest() : dir(fs::temp_directory_path() / fs::u8path("recent_games_中文")) {
        fs::remove_all(dir);
        fs::create_directories(dir);
        list = (dir / "studio.json").generic_u8string();
    }
    ~RecentGamesTest() override {
        std::error_code ec;
        fs::remove_all(dir, ec);
    }
    // A game with one map of 3x1 cells, whose middle one is a wall.
    std::string Game(const std::string& name, const std::string& saves = "") {
        const fs::path game = dir / fs::u8path(name);
        fs::create_directories(game / "Resources" / "data");
        fs::create_directories(game / "Resources" / "maps");
        Write(game / "Resources" / "maps" / "Room1_ground.csv", "0,0,0\n");
        Write(game / "Resources" / "maps" / "Room1_props.csv", "-1,999,-1\n");
        Write(game / "Resources" / "data" / "tiles.json", R"({"tiles": [{"id": 0, "texture": "Grass1.png", "walkable": true}]})");
        Write(game / "Resources" / "data" / "props.json", R"({"props": [{"id": 999, "comment": "WALL", "textures": [], "walkable": false}]})");
        for (const char* file : {"npcs", "items"}) Write(game / "Resources" / "data" / (std::string(file) + ".json"), std::string("{\"") + file + "\": []}");
        Json(name, R"({"title": ")" + name + R"(", "saves": ")" + (saves.empty() ? "s-" + std::to_string(++m_Count) : saves) +
                       R"(", "start": {"map": "Room1", "x": 0, "y": 0}, "money": false})");
        return game.generic_u8string();
    }
    void Json(const std::string& name, const std::string& text) { Write(dir / fs::u8path(name) / "Resources" / "data" / "game.json", text); }
    static void Write(const fs::path& path, const std::string& text) { std::ofstream(path, std::ios::binary) << text; }
    static std::vector<std::string> Titles(const RecentGames& games) {
        std::vector<std::string> out;
        for (const auto& g : games.All()) out.push_back(g.title);
        return out;
    }
    using Texts = std::vector<std::string>;
    fs::path dir;
    std::string list;

private:
    int m_Count = 0;
};

}  // namespace

TEST_F(RecentGamesTest, TheLastOpenedIsFirstAndOnlyOnce) {
    const std::string a = Game("A"), b = Game("館");
    RecentGames games(list);
    EXPECT_TRUE(games.All().empty());
    EXPECT_EQ(games.Add(a), "");
    EXPECT_EQ(games.Add(b), "");
    EXPECT_EQ(Titles(games), (Texts{"館", "A"}));
    EXPECT_EQ(games.Add(a + "/../A"), "");   // the same folder, written otherwise
    EXPECT_EQ(Titles(games), (Texts{"A", "館"}));
    EXPECT_EQ(Titles(RecentGames(list)), (Texts{"A", "館"}));
    EXPECT_EQ(games.All()[1].problem, "");
}

TEST_F(RecentGamesTest, TakingOffTheListLeavesTheFiles) {
    const std::string a = Game("A");
    RecentGames games(list);
    games.Add(a);
    EXPECT_EQ(games.Remove(a), "");
    EXPECT_TRUE(games.All().empty());
    EXPECT_TRUE(GameFile::Exists(a + "/Resources"));
}

TEST_F(RecentGamesTest, AGameThatIsGoneStaysAndSaysSo) {
    const std::string a = Game("A");
    RecentGames games(list);
    games.Add(a);
    fs::remove_all(fs::u8path(a));
    games.Refresh();
    ASSERT_EQ(games.All().size(), 1u);
    EXPECT_EQ(games.All()[0].title, "A");
    EXPECT_NE(games.All()[0].problem.find("can't be found"), std::string::npos);
    EXPECT_FALSE(games.All()[0].canMend);
    EXPECT_EQ(games.Remove(a), "");
    EXPECT_TRUE(games.All().empty());
}

TEST_F(RecentGamesTest, ABrokenListIsKeptAndBegunAgain) {
    for (const char* broken : {"{ \"games\": [", "[]", "{\"games\": 5}"}) {
        Write(fs::u8path(list), broken);
        RecentGames games(list);
        EXPECT_TRUE(games.All().empty());
        EXPECT_TRUE(fs::exists(fs::u8path(list + ".broken")));
        EXPECT_EQ(games.Add(Game("A")), "");
        EXPECT_EQ(Titles(RecentGames(list)), Texts{"A"});
        EXPECT_TRUE(games.WasBroken());
        EXPECT_FALSE(RecentGames(list).WasBroken());
    }
    EXPECT_TRUE(fs::exists(fs::u8path(list + ".broken3")));   // each is kept
    EXPECT_FALSE(fs::exists(fs::u8path(list + ".broken4")));
    Write(fs::u8path(list), R"({"games": [3, "", null]})");
    EXPECT_TRUE(RecentGames(list).All().empty());
}

TEST_F(RecentGamesTest, AskingAboutACopyReadsNoFiles) {
    const std::string a = Game("A", "same-1"), b = Game("B", "same-1");
    RecentGames games(list);
    games.Add(a);
    games.Add(b);
    fs::remove_all(fs::u8path(a));   // asked in every frame, so from what is known
    EXPECT_EQ(games.SharesSaves(b), a);
    EXPECT_EQ(games.SharesSaves(a), "");   // it was there first
    EXPECT_EQ(games.Find(a).title, "A");
}

TEST_F(RecentGamesTest, LooksAtTheGamesInAThread) {
    const std::string a = Game("A"), b = Game("B");
    Json("A", R"({"title": "Old", "saves": "a-1", "start": {"map": "Room1", "x": 0, "y": 0}})");
    { RecentGames first(list); first.Add(a); first.Add(b); }
    RecentGames games(list, false);
    EXPECT_EQ(Titles(games), (Texts{"B", "A"}));   // the folders' names so far
    const auto wait = [&] {
        for (int i = 0; i < 1000 && games.Looking(); ++i, std::this_thread::sleep_for(std::chrono::milliseconds(5))) games.Poll();
        return !games.Looking();
    };
    games.LookLater();
    ASSERT_TRUE(wait());
    EXPECT_EQ(Titles(games), (Texts{"B", "Old"}));
    games.LookLater();
    games.Remove(b);   // meanwhile: what the thread finds of B doesn't bring it back
    Json("A", R"({"title": "New", "saves": "a-1", "start": {"map": "Room1", "x": 0, "y": 0}})");
    ASSERT_TRUE(wait());
    EXPECT_EQ(Titles(games), Texts{"New"});
}

TEST_F(RecentGamesTest, TwoStudiosShareTheList) {
    const std::string a = Game("A"), b = Game("B");
    RecentGames one(list), other(list);
    one.Add(a);
    EXPECT_EQ(other.Add(b), "");
    EXPECT_EQ(Titles(RecentGames(list)), (Texts{"B", "A"}));
}

TEST_F(RecentGamesTest, ACopyIsKnownByItsSaves) {
    const std::string a = Game("A", "the-same-1234"), b = Game("B", "the-same-1234"), c = Game("C");
    RecentGames games(list);
    games.Add(a);
    games.Add(b);
    games.Add(c);
    EXPECT_EQ(games.SharesSaves(b), a);
    EXPECT_EQ(games.SharesSaves(c), "");
    EXPECT_EQ(GameMend::OwnSaves(b, "b-5678"), "");
    games.Refresh();
    EXPECT_EQ(games.SharesSaves(b), "");
    std::vector<std::string> errors;
    const GameFile file = GameFile::Load(b + "/Resources", errors);
    EXPECT_EQ(errors, Texts{});
    EXPECT_EQ(file.saves, "b-5678");
    EXPECT_EQ(file.title, "B");
}

TEST_F(RecentGamesTest, MendingKeepsWhatCanBeUsed) {
    const std::string a = Game("A");
    const auto mended = [&] {
        EXPECT_TRUE(RecentGames::Look(a).canMend);
        EXPECT_EQ(GameMend::Mend(a, "new-1234"), "");
        std::vector<std::string> errors;
        const GameFile file = GameFile::Load(a + "/Resources", errors);
        EXPECT_EQ(errors, Texts{});
        EXPECT_EQ(file.start.map, "Room1");
        EXPECT_NE(file.start.x, 1);   // the wall
        return file;
    };
    Json("A", "{ \"title\": ");   // nothing can be read
    EXPECT_EQ(RecentGames::Look(a).problem, "can't be opened: its file game.json is damaged (line 1)");
    EXPECT_EQ(mended().title, "A");
    Json("A", R"({"title": "Mine", "saves": "kept-1", "money": false, "start": {"map": "Gone", "x": 0, "y": 0}, "bag": 7})");
    EXPECT_EQ(RecentGames::Look(a).problem, "can't be opened: a mistake in its file game.json: bag: must be true or false");
    const GameFile file = mended();
    EXPECT_EQ(file.title, "Mine");
    EXPECT_EQ(file.saves, "kept-1");
    EXPECT_FALSE(file.money);
    EXPECT_TRUE(file.bag);
    size_t copies = 0;
    for ([[maybe_unused]] const auto& e : fs::directory_iterator(fs::u8path(a + "/mapview/backup"))) ++copies;
    EXPECT_EQ(copies, 2u);

    fs::remove(fs::u8path(a + "/Resources/data/game.json"));
    EXPECT_EQ(mended().saves, "new-1234");
}

TEST_F(RecentGamesTest, AGameWithoutAMapCantBeMended) {
    const std::string a = Game("A");
    Json("A", "{");
    Write(fs::u8path(a + "/Resources/maps/Room1_props.csv"), "999,999,999\n");
    EXPECT_EQ(GameMend::Mend(a, "new-1234"), "it has no map a new game could start on");
    std::ifstream in(fs::u8path(a + "/Resources/data/game.json"));
    EXPECT_EQ(std::string(std::istreambuf_iterator<char>(in), {}), "{");
}
