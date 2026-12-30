// A new game: a copy of the starter with a title and saves of its own, or nothing at all.
#include "GameFile.hpp"
#include "GameFolder.hpp"

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <set>

namespace fs = std::filesystem;
using Texts = std::vector<std::string>;

namespace {

std::string Said(const fs::path& path) { return path.generic_u8string(); }

void Write(const fs::path& path, const std::string& text) {
    fs::create_directories(path.parent_path());
    std::ofstream(path, std::ios::binary) << text;
}
std::string Read(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}

class GameFolderTest : public testing::Test {
protected:
    void SetUp() override {
        m_Dir = fs::temp_directory_path() / fs::u8path("game_folder_中文");
        fs::remove_all(m_Dir);
        Write(m_Dir / "starter" / "Resources" / "data" / "game.json", R"({
  "title": "Starter", "saves": "starter",
  "start": { "map": "Room1",  "x": 2, "y": 3 },
  "money": false
}
)");
        Write(m_Dir / "starter" / "Resources" / "maps" / "Room1_ground.csv", "1,2\r\n");
        Write(m_Dir / "starter" / "Resources" / ".copied-by-build", "");
        Write(m_Dir / "starter" / "starter.play", "quit\n");
    }
    void TearDown() override { fs::remove_all(m_Dir); }

    std::string New(const fs::path& folder, const std::string& title = "The Old Library", unsigned random = 7) const {
        return GameFolder::New(Said(m_Dir / "starter"), Said(folder), title, random);
    }
    // Every path under the test's folder, to see that nothing was left or changed.
    std::set<std::string> All() const {
        std::set<std::string> out;
        for (const auto& e : fs::recursive_directory_iterator(m_Dir)) out.insert(Said(e.path().lexically_relative(m_Dir)));
        return out;
    }
    fs::path m_Dir;
};

}  // namespace

TEST_F(GameFolderTest, ANewGameIsTheStarterWithItsOwnTitleAndSaves) {
    const fs::path game = m_Dir / "My games" / fs::u8path("Café");
    ASSERT_EQ(New(game, "Café \"Noir\" 中文"), "");
    Texts errors;
    const GameFile file = GameFile::Load(Said(game / "Resources"), errors);
    EXPECT_EQ(errors, Texts{});
    EXPECT_EQ(file.title, "Café \"Noir\" 中文");
    EXPECT_EQ(file.saves.rfind("caf-noir-", 0), 0u) << file.saves;
    EXPECT_EQ(file.start.map, "Room1");
    EXPECT_FALSE(file.money);
    // The rest of the file as the starter has it, and only what a game is.
    EXPECT_NE(Read(game / "Resources/data/game.json").find("  \"start\": { \"map\": \"Room1\",  \"x\": 2, \"y\": 3 },\n"), std::string::npos);
    EXPECT_EQ(Read(game / "Resources/maps/Room1_ground.csv"), "1,2\r\n");
    std::set<std::string> made;
    for (const auto& e : fs::recursive_directory_iterator(m_Dir / "My games")) made.insert(Said(e.path().lexically_relative(game)));
    EXPECT_EQ(made, (std::set<std::string>{".", "Resources", "Resources/data", "Resources/data/game.json", "Resources/maps",
                                           "Resources/maps/Room1_ground.csv"}));
}

TEST_F(GameFolderTest, TwoGamesWithOneTitleDontShareSaves) {
    ASSERT_EQ(New(m_Dir / "a", "Twice", 1), "");
    ASSERT_EQ(New(m_Dir / "b", "Twice", 2), "");
    Texts errors;
    EXPECT_NE(GameFile::Load(Said(m_Dir / "a/Resources"), errors).saves, GameFile::Load(Said(m_Dir / "b/Resources"), errors).saves);
    EXPECT_EQ(errors, Texts{});
}

TEST_F(GameFolderTest, TheSavesNameIsOneForEveryTitle) {
    EXPECT_EQ(GameFolder::NewSaves("The Old Library", 0), "the-old-library-0000");
    EXPECT_EQ(GameFolder::NewSaves("  ..What?!  ", 36 * 36 * 36), "what-0001");
    EXPECT_EQ(GameFolder::NewSaves("中文", 35), "game-z000");
    for (const std::string& title : {std::string(300, 'x'), std::string(54, 'x') + " yy", std::string("../../x"), std::string("CON")})
        for (const unsigned random : {0u, 12345u, 4294967295u})
            EXPECT_TRUE(GameFile::SavesOk(GameFolder::NewSaves(title, random))) << GameFolder::NewSaves(title, random);
}

TEST_F(GameFolderTest, AFolderWithSomethingInItIsLeftAsItIs) {
    Write(m_Dir / "mine" / "letter.txt", "dear");
    const auto before = All();
    EXPECT_NE(New(m_Dir / "mine").find("isn't empty"), std::string::npos);
    EXPECT_EQ(All(), before);
    EXPECT_EQ(Read(m_Dir / "mine/letter.txt"), "dear");
}

TEST_F(GameFolderTest, AnEmptyFolderIsUsed) {
    fs::create_directories(m_Dir / "empty");
    ASSERT_EQ(New(Said(m_Dir / "empty") + "/"), "");
    EXPECT_TRUE(GameFile::Exists(Said(m_Dir / "empty/Resources")));
    EXPECT_EQ(std::distance(fs::directory_iterator(m_Dir / "empty"), {}), 1);   // the name it was made under is gone
}

TEST_F(GameFolderTest, WhatCantBeMadeLeavesNothing) {
    Write(m_Dir / "file", "x");
    const auto before = All();
    EXPECT_NE(New(m_Dir / "file").find("is a file, not a folder"), std::string::npos);
    EXPECT_NE(New(m_Dir / "file" / "deep" / "game").find("file is a file"), std::string::npos);
    EXPECT_NE(New(m_Dir / "starter" / "game").find("inside another game"), std::string::npos);
    EXPECT_NE(New(m_Dir / "starter" / "Resources" / "maps" / "game").find("inside another game"), std::string::npos);
    EXPECT_NE(New(m_Dir / "game", " \t").find("needs a title"), std::string::npos);
    EXPECT_NE(New(m_Dir / "game", "\xff").find("UTF-8"), std::string::npos);
    EXPECT_NE(GameFolder::New(Said(m_Dir / "nowhere"), Said(m_Dir / "game"), "T", 1).find("is missing"), std::string::npos);
    EXPECT_EQ(All(), before);
}

TEST_F(GameFolderTest, ACopyThatFailsLeavesNothing) {
    // A starter whose game.json can't take the title: found only once everything is copied.
    Write(m_Dir / "broken" / "Resources" / "data" / "game.json", "{ \"title\": ");
    fs::create_directories(m_Dir / "empty");
    const auto before = All();
    EXPECT_NE(GameFolder::New(Said(m_Dir / "broken"), Said(m_Dir / "new" / "deep" / "game"), "T", 1), "");
    EXPECT_NE(GameFolder::New(Said(m_Dir / "broken"), Said(m_Dir / "empty"), "T", 1), "");
    EXPECT_EQ(All(), before);
}

TEST_F(GameFolderTest, ANameInTheWayIsNotTouched) {
    fs::create_directories(m_Dir / "new-game-7000");   // the name it would be made under
    Write(m_Dir / "new-game-7000" / "mine.txt", "mine");
    const auto before = All();
    EXPECT_NE(New(m_Dir / "game").find("is in the way"), std::string::npos);
    EXPECT_EQ(All(), before);
}

TEST_F(GameFolderTest, ProblemSaysItBeforeAnythingIsMade) {
    EXPECT_EQ(GameFolder::Problem(Said(m_Dir / "new" / "game"), "T"), "");
    EXPECT_EQ(GameFolder::Problem("", "T"), "A game needs a folder.");
    EXPECT_FALSE(fs::exists(m_Dir / "new"));
#ifdef _WIN32
    const std::string letters = GameFolder::Problem(Said(m_Dir / "Who?" / "game"), "T");
    EXPECT_NE(letters.find("can't be called Who?: Windows allows none of < > : \" / \\ | ? *"), std::string::npos) << letters;
    EXPECT_NE(GameFolder::Problem(Said(m_Dir / "a\tb"), "T").find("can't be seen"), std::string::npos);
    std::error_code ec;
    for (char drive = 'Z'; drive > 'C'; --drive) {
        const std::string root = std::string(1, drive) + ":";
        if (fs::exists(root + "/", ec)) continue;
        EXPECT_EQ(GameFolder::Problem(root + "/games/new", "T"), "There is no drive " + root + " now. Choose a folder on another one.");
        break;
    }
    EXPECT_NE(GameFolder::Problem(Said(m_Dir / std::string(150, 'x')), "T").find("too long for Windows"), std::string::npos);
#endif
}

// `link` leads to the folder `to`. On Windows a junction: it needs no rights, a symbolic link does.
static void Link(const fs::path& link, const fs::path& to) {
#ifdef _WIN32
    const std::wstring command = L"mklink /J \"" + fs::path(link).make_preferred().wstring() + L"\" \"" +
                                 fs::path(to).make_preferred().wstring() + L"\" >NUL";
    ASSERT_EQ(_wsystem(command.c_str()), 0);
#else
    fs::create_directory_symlink(to, link);
#endif
}

TEST_F(GameFolderTest, LinksAreFollowedToWhereTheGameWouldBe) {
    fs::create_directories(m_Dir / "gone");
    fs::create_directories(m_Dir / "elsewhere");
    Link(m_Dir / "nowhere", m_Dir / "gone");
    Link(m_Dir / "maps", m_Dir / "starter" / "Resources" / "maps");
    Link(m_Dir / "good", m_Dir / "elsewhere");
    fs::remove(m_Dir / "gone");
    for (const char* folder : {"nowhere", "nowhere/new/game"})
        EXPECT_EQ(New(m_Dir / folder), Said(m_Dir / "nowhere") + " is a link to a place that isn't there. Choose another folder.");
    EXPECT_NE(New(m_Dir / "maps" / "game").find("inside another game"), std::string::npos);
    EXPECT_FALSE(fs::exists(m_Dir / "starter/Resources/maps/game"));
    EXPECT_EQ(New(m_Dir / "good" / "game"), "");
    EXPECT_TRUE(GameFile::Exists(Said(m_Dir / "elsewhere/game/Resources")));
    for (const char* link : {"nowhere", "maps", "good"}) fs::remove(m_Dir / link);
}

TEST_F(GameFolderTest, NewGamesAreProposedInTheDocuments) {
    const std::string folder = GameFolder::Documents();
    EXPECT_TRUE(fs::u8path(folder).is_absolute()) << folder;
    EXPECT_EQ(fs::u8path(folder).filename(), "RPGEngine Games");
}
