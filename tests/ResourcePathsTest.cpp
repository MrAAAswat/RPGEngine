#include "ResourcePaths.hpp"
#include "SaveSystem.hpp"
#include "UiWidgets.hpp"
#include <gtest/gtest.h>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#ifdef _WIN32
#include <process.h>
#else
#include <unistd.h>
#endif

namespace fs = std::filesystem;

namespace {

void SetEnv(const char* name, const std::string& value) {
#ifdef _WIN32
    _putenv_s(name, value.c_str());
#else
    setenv(name, value.c_str(), 1);
#endif
}

void UnsetEnv(const char* name) {
#ifdef _WIN32
    _putenv_s(name, "");
#else
    unsetenv(name);
#endif
}

std::string Normal(const fs::path& p) {
    std::string s = fs::absolute(p).lexically_normal().generic_string();
    while (s.size() > 1 && s.back() == '/') s.pop_back();
    return s;
}

std::string ProcessId() {
#ifdef _WIN32
    return std::to_string(_getpid());
#else
    return std::to_string(getpid());
#endif
}

// A temp folder of this process's own, removed at the end: ctest -j runs each
// test in a process, and two that use a folder of the same name would take each
// other's files away. fs::temp_directory_path() and testing::TempDir() give it
// from here on. The per-user folder is in it, so the real one keeps its saves.
class TempFolderEnvironment : public ::testing::Environment {
public:
    void SetUp() override {
        m_Dir = fs::temp_directory_path() / ("rpgengine_tests_" + ProcessId());
        fs::remove_all(m_Dir);   // left by a process that was stopped
        fs::create_directories(m_Dir);
        for (const char* name : {"TMP", "TEMP", "TMPDIR", "TEST_TMPDIR"}) SetEnv(name, m_Dir.string());
        SetEnv("RPGENGINE_USER_DIR", (m_Dir / "user").string());
    }
    void TearDown() override {
        std::error_code ec;
        fs::remove_all(m_Dir, ec);
    }

private:
    fs::path m_Dir;
};
const auto* const g_TempFolder = ::testing::AddGlobalTestEnvironment(new TempFolderEnvironment);

class ResourcePathsTest : public ::testing::Test {
protected:
    fs::path m_Temp;
    void SetUp() override {
        m_Temp = fs::temp_directory_path() /
                 ("rpgengine_paths_" + std::string(::testing::UnitTest::GetInstance()
                                                     ->current_test_info()->name()));
        fs::remove_all(m_Temp);
        fs::create_directories(m_Temp);
    }
    void TearDown() override {
        UnsetEnv("RPGENGINE_RESOURCE_DIR");
        fs::remove_all(m_Temp);
    }
};

} // namespace

TEST_F(ResourcePathsTest, RootIsTheSourceTreeWhenRunFromTheBuildFolder) {
    // Nothing is installed next to the test executable, so the dev fallback wins.
    EXPECT_EQ(ResourcePaths::Root(), Normal(fs::u8path(DEV_RESOURCE_DIR)));
    EXPECT_TRUE(fs::exists(fs::u8path(ResourcePaths::Get("data/npcs.json"))));
}

TEST_F(ResourcePathsTest, GetJoinsWithOrWithoutLeadingSlash) {
    EXPECT_EQ(ResourcePaths::Get("UI/Box.png"), ResourcePaths::Root() + "/UI/Box.png");
    EXPECT_EQ(ResourcePaths::Get("/UI/Box.png"), ResourcePaths::Root() + "/UI/Box.png");
    EXPECT_EQ(ResourcePath("maps/level"), ResourcePaths::Root() + "/maps/level");
}

TEST_F(ResourcePathsTest, EnvironmentVariableOverridesRoot) {
    SetEnv("RPGENGINE_RESOURCE_DIR", m_Temp.string());
    EXPECT_EQ(ResourcePaths::Detail::FindRoot(), Normal(m_Temp));
}

TEST_F(ResourcePathsTest, MissingOverrideFallsThrough) {
    SetEnv("RPGENGINE_RESOURCE_DIR", (m_Temp / "does_not_exist").string());
    EXPECT_EQ(ResourcePaths::Detail::FindRoot(), Normal(fs::u8path(DEV_RESOURCE_DIR)));
}

TEST_F(ResourcePathsTest, MissingFilesComeFromAssetsFrom) {
    // A game folder that takes the files it lacks from another (assets-from.txt).
    const fs::path game = m_Temp / "game", main = m_Temp / "main";
    fs::create_directories(game / "Fonts");
    fs::create_directories(main / "Fonts");
    auto touch = [](const fs::path& p) { std::ofstream(p) << "x"; };
    touch(game / "Fonts" / "own.ttf");
    touch(main / "Fonts" / "own.ttf");
    touch(main / "Fonts" / "shared.ttf");
    const std::string root = game.generic_u8string();
    EXPECT_EQ(ResourcePaths::Detail::ReadAssetsFrom(root), "");
    std::ofstream(game / "assets-from.txt") << "../main/\r\n";
    const std::string from = ResourcePaths::Detail::ReadAssetsFrom(root);
    EXPECT_EQ(from, main.lexically_normal().generic_u8string());

    using ResourcePaths::Detail::Resolve;
    EXPECT_EQ(Resolve(root, from, "Fonts/own.ttf"), root + "/Fonts/own.ttf");         // its own first
    EXPECT_EQ(Resolve(root, from, "Fonts/shared.ttf"), from + "/Fonts/shared.ttf");   // then the other's
    EXPECT_EQ(Resolve(root, from, "Fonts/none.ttf"), root + "/Fonts/none.ttf");       // a missing file stays its own
    EXPECT_EQ(Resolve(root, "", "Fonts/shared.ttf"), root + "/Fonts/shared.ttf");
    EXPECT_EQ(Resolve(root, from, ""), root);

    std::ofstream(game / "assets-from.txt") << (m_Temp / "nowhere").u8string();
    EXPECT_EQ(ResourcePaths::Detail::ReadAssetsFrom(root), "");   // not a folder
}

TEST_F(ResourcePathsTest, AGamesOwnFontsComeBeforeTheFinals) {
    using ResourcePaths::Detail::FontIn;
    const fs::path game = m_Temp / "game", main = m_Temp / "main";
    fs::create_directories(game / "Fonts");
    fs::create_directories(main / "Fonts");
    auto touch = [](const fs::path& p) { std::ofstream(p) << "x"; };
    touch(main / "Fonts" / "power clear.ttf");
    touch(main / "Fonts" / "micross.ttf");
    const std::string root = game.generic_u8string(), from = main.generic_u8string();
    EXPECT_EQ(FontIn(from, "", "text"), from + "/Fonts/power clear.ttf");   // The Finals
    EXPECT_EQ(FontIn(from, "", "menu"), from + "/Fonts/micross.ttf");
    EXPECT_EQ(FontIn(root, from, "text"), from + "/Fonts/power clear.ttf");   // a game that takes its files from there
    EXPECT_EQ(FontIn(root, from, "menu"), from + "/Fonts/micross.ttf");
    touch(game / "Fonts" / "text.ttf");
    EXPECT_EQ(FontIn(root, from, "text"), root + "/Fonts/text.ttf");
    EXPECT_EQ(FontIn(root, from, "menu"), root + "/Fonts/text.ttf");   // one font is enough
    touch(game / "Fonts" / "menu.ttf");
    EXPECT_EQ(FontIn(root, from, "text"), root + "/Fonts/text.ttf");
    EXPECT_EQ(FontIn(root, from, "menu"), root + "/Fonts/menu.ttf");
}

TEST(TextAtTest, ATextsPixelsAreOnTheScreens) {
    // 37 pixels high in the middle of a pixel's row: its lowest and highest rows would be half a pixel off.
    EXPECT_EQ(Ui::OnPixels(0, 66, {101, 37}), glm::vec2(0.5f, 66.5f));
    EXPECT_EQ(Ui::OnPixels(0, 66, {100, 36}), glm::vec2(0, 66));
    EXPECT_EQ(Ui::OnPixels(-220, 182.5f, {100, 29}), glm::vec2(-220, 182.5f));
    // The Finals' fonts are drawn where they always were.
    EXPECT_FALSE(ResourcePaths::HasOwnFont("text"));
    EXPECT_EQ(Ui::TextAt("menu", 0, 66, {101, 37}), glm::vec2(0, 66));
}

TEST_F(ResourcePathsTest, TheTestsTempFolderIsThisProcesssOwn) {
    const std::string own = "rpgengine_tests_" + ProcessId();
    EXPECT_NE(fs::temp_directory_path().generic_string().find(own), std::string::npos) << fs::temp_directory_path();
    EXPECT_NE(testing::TempDir().find(own), std::string::npos) << testing::TempDir();
}

TEST_F(ResourcePathsTest, UserDirIsCreated) {
    const fs::path dir = m_Temp / "nested" / "user";
    const char* old = std::getenv("RPGENGINE_USER_DIR");
    const std::string saved = old ? old : "";
    SetEnv("RPGENGINE_USER_DIR", dir.string());
    EXPECT_EQ(ResourcePaths::Detail::FindUserDir(), Normal(dir));
    EXPECT_TRUE(fs::is_directory(dir));
    SetEnv("RPGENGINE_USER_DIR", saved);
}

TEST_F(ResourcePathsTest, SavesAndSettingsGoInTheUserDir) {
    const std::string user = ResourcePaths::UserDir();
    EXPECT_EQ(user, Normal(fs::temp_directory_path() / "user"));
    EXPECT_EQ(SaveSystem::SlotPath(2), user + "/save_slot_2.json");
    EXPECT_EQ(ResourcePaths::UserFile("settings.json"), user + "/settings.json");
}

TEST_F(ResourcePathsTest, LegacyFilesAreCopiedOnceWithoutOverwriting) {
    const fs::path oldDir = m_Temp / "old";
    const fs::path newDir = m_Temp / "new";
    fs::create_directories(oldDir);
    fs::create_directories(newDir);
    std::ofstream(oldDir / "save_slot_0.json") << "old0";
    std::ofstream(oldDir / "save_slot_1.json") << "old1";
    std::ofstream(oldDir / "settings.json") << "oldsettings";
    std::ofstream(oldDir / "unrelated.json") << "x";
    std::ofstream(newDir / "save_slot_1.json") << "new1";   // already migrated / newer

    EXPECT_EQ(ResourcePaths::Detail::CopyLegacyUserFiles(oldDir.string(), newDir.string()), 2);

    auto read = [](const fs::path& p) {
        std::ifstream f(p);
        return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    };
    EXPECT_EQ(read(newDir / "save_slot_0.json"), "old0");
    EXPECT_EQ(read(newDir / "save_slot_1.json"), "new1");   // not overwritten
    EXPECT_EQ(read(newDir / "settings.json"), "oldsettings");
    EXPECT_FALSE(fs::exists(newDir / "unrelated.json"));
    EXPECT_TRUE(fs::exists(oldDir / "save_slot_0.json"));    // originals are kept

    // A second run copies nothing.
    EXPECT_EQ(ResourcePaths::Detail::CopyLegacyUserFiles(oldDir.string(), newDir.string()), 0);
}

TEST_F(ResourcePathsTest, EncounterKeysStayRelativeToTheResourceFolder) {
    // App builds "Resources/" + the map path relative to Root(), which must
    // match the keys in encounters.json wherever Resources/ was loaded from.
    EXPECT_EQ("Resources/" + SaveSystem::ToRelativeMapPath(ResourcePath("maps/level")),
              "Resources/maps/level");
}
