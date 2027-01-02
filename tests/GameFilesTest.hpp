#pragma once
// A copy of the game's files that a test writes over and edits as the Studio does: the whole game
// (GameRuleSet, StoryIndex) reads the copy meanwhile.
#include "ContentTools.hpp"
#include "EditJournal.hpp"
#include "ResourcePaths.hpp"
#include "StoryEditor.hpp"
#include "TestHelpers.hpp"

#include <gtest/gtest.h>

#include <chrono>
#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;
using json = nlohmann::json;
using ordered_json = nlohmann::ordered_json;

class GameFilesTest : public ::testing::Test {
protected:
    void SetUp() override {
        InitDatabasesOnce();
        const std::string real = ResourcePaths::Root();
        m_Dir = fs::temp_directory_path() / ("rpgengine_files_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        fs::create_directories(m_Dir);
        for (const char* folder : {"data", "maps", "schemas"}) fs::copy(fs::u8path(real) / folder, m_Dir / folder, fs::copy_options::recursive);
        std::ofstream(m_Dir / "assets-from.txt") << real << "\n";
        m_Real = ResourcePaths::Detail::UseRoot(Root());
    }
    void TearDown() override {
        ResourcePaths::Detail::UseRoot(m_Real);
        std::error_code ec;
        fs::remove_all(m_Dir, ec);
    }
    std::string Root() const { return m_Dir.generic_u8string(); }
    void Write(const std::string& file, const std::string& text) const { std::ofstream(m_Dir / "data" / file, std::ios::binary) << text; }
    std::string Data(const std::string& file) const {
        std::ifstream in(m_Dir / "data" / file, std::ios::binary);
        return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    }
    // What the game makes of the files now.
    StoryIndex Index() const {
        const ContentTools::GameRuleSet game;
        StoryIndex index = game.Story();
        EXPECT_EQ(index.BrokenEntries(), std::vector<std::string>{});
        return index;
    }
    // Writes an edit as one step.
    void Do(const StoryEditor::Edit& edit) {
        ASSERT_TRUE(edit.Ok()) << edit.error;
        std::vector<EditJournal::Write> writes;
        for (const auto& f : edit.files) writes.push_back({f.path, f.after, f.before});
        ASSERT_EQ(journal.Do(writes, edit.what, status), SafeFile::Result::DONE) << status;
    }
    EditJournal journal{(fs::temp_directory_path() / "rpgengine_files_backup").generic_u8string()};
    std::string status;

private:
    fs::path m_Dir;
    std::string m_Real;
};
