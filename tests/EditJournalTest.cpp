// EditJournal: undo for whole files, a step over several files all or none,
// a copy before the first change, and outside changes ending only their steps.
#include "EditJournal.hpp"

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <sstream>

namespace fs = std::filesystem;

namespace {

class EditJournalTest : public ::testing::Test {
protected:
    void SetUp() override {
        dir = fs::temp_directory_path() / (std::string("rpgengine_journal_") + ::testing::UnitTest::GetInstance()->current_test_info()->name());
        fs::remove_all(dir);
        fs::create_directories(dir);
        a = Put("a.json", "{\"a\": 1}\n");
        b = Put("b.txt", "B 0 0 -> C 1 1\n");
    }
    void TearDown() override {
        std::error_code ec;
        fs::remove_all(dir, ec);
    }
    std::string Put(const std::string& name, const std::string& text) {
        const fs::path path = dir / name;
        std::ofstream(path, std::ios::binary) << text;
        return path.generic_u8string();
    }
    static std::string Get(const std::string& path) {
        std::ifstream in(fs::u8path(path), std::ios::binary);
        std::ostringstream s;
        s << in.rdbuf();
        return s.str();
    }
    std::vector<fs::path> Backups() const {
        std::vector<fs::path> files;
        if (fs::exists(dir / "backup"))
            for (const auto& e : fs::directory_iterator(dir / "backup")) files.push_back(e.path());
        return files;
    }
    std::string Backup() const { return (dir / "backup").generic_u8string(); }

    fs::path dir;
    std::string a, b, status;
};

}  // namespace

TEST_F(EditJournalTest, AStepOverTwoFilesIsAllOrNothing) {
    EditJournal journal(Backup());
    ASSERT_EQ(journal.Do({{a, "{\"a\": 2}\n"}, {b, ""}}, "two files", status), SafeFile::Result::DONE) << status;
    EXPECT_EQ(Get(a), "{\"a\": 2}\n");
    EXPECT_EQ(Get(b), "");
    EXPECT_EQ(journal.History(), std::vector<std::string>{"two files"});
    ASSERT_EQ(journal.Undo(status), SafeFile::Result::DONE) << status;
    EXPECT_EQ(status, "undone: two files");
    EXPECT_EQ(Get(a), "{\"a\": 1}\n");
    EXPECT_EQ(Get(b), "B 0 0 -> C 1 1\n");
    ASSERT_EQ(journal.Redo(status), SafeFile::Result::DONE) << status;
    EXPECT_EQ(Get(b), "");
    ASSERT_EQ(journal.Undo(status), SafeFile::Result::DONE) << status;

    // One of the two was changed outside: neither is written.
    Put("b.txt", "edited by hand\n");
    EXPECT_EQ(journal.Do({{a, "{\"a\": 3}\n"}, {b, "x\n"}}, "again", status), SafeFile::Result::CHANGED);
    EXPECT_NE(status.find("b.txt was changed outside"), std::string::npos) << status;
    EXPECT_EQ(Get(a), "{\"a\": 1}\n");
    EXPECT_EQ(Get(b), "edited by hand\n");
    EXPECT_TRUE(journal.CanRedo());   // nothing new was done

    // A file that can't be read: nothing is written either.
    const std::string missing = (dir / "missing" / "c.txt").generic_u8string();
    EXPECT_NE(journal.Do({{a, "{\"a\": 4}\n"}, {missing, "c"}}, "with a missing one", status), SafeFile::Result::DONE);
    EXPECT_EQ(Get(a), "{\"a\": 1}\n");
}

TEST_F(EditJournalTest, AnOutsideChangeEndsOnlyStepsThatTouchedIt) {
    EditJournal journal(Backup());
    ASSERT_EQ(journal.Do({{a, "{\"a\": 2}\n"}}, "a", status), SafeFile::Result::DONE);
    ASSERT_EQ(journal.Do({{b, "b\n"}}, "b", status), SafeFile::Result::DONE);
    ASSERT_EQ(journal.Do({{a, "{\"a\": 3}\n"}, {b, "bb\n"}}, "both", status), SafeFile::Result::DONE);
    ASSERT_EQ(journal.Undo(status), SafeFile::Result::DONE);   // "both" is undone, still redoable
    Put("a.json", "{\"a\": 9}\n");
    EXPECT_EQ(journal.Sync(), std::vector<std::string>{"a.json"});
    EXPECT_EQ(journal.History(), std::vector<std::string>{"b"});
    EXPECT_FALSE(journal.CanRedo());
    ASSERT_EQ(journal.Undo(status), SafeFile::Result::DONE) << status;
    EXPECT_EQ(Get(b), "B 0 0 -> C 1 1\n");
    EXPECT_EQ(Get(a), "{\"a\": 9}\n");   // the outside change stays
    EXPECT_EQ(journal.Text(a), "{\"a\": 9}\n");
    EXPECT_TRUE(journal.Sync().empty());
}

TEST_F(EditJournalTest, BackupBeforeFirstChange) {
    EditJournal journal(Backup());
    ASSERT_EQ(journal.Do({{a, "{\"a\": 2}\n"}}, "first", status), SafeFile::Result::DONE);
    EXPECT_NE(status.find("the file as it was: " + Backup() + "/a_"), std::string::npos) << status;
    ASSERT_EQ(journal.Do({{a, "{\"a\": 3}\n"}}, "second", status), SafeFile::Result::DONE);
    EXPECT_EQ(status, "second");
    const auto copies = Backups();
    ASSERT_EQ(copies.size(), 1u);
    EXPECT_EQ(copies[0].extension(), ".json");
    EXPECT_EQ(Get(copies[0].generic_u8string()), "{\"a\": 1}\n");
}

TEST_F(EditJournalTest, NoBackupNoWrite) {
    Put("backup", "a file where the folder should be");
    EditJournal journal(Backup());
    EXPECT_EQ(journal.Do({{a, "{\"a\": 2}\n"}}, "first", status), SafeFile::Result::FAILED);
    EXPECT_NE(status.find("can't keep a copy of a.json"), std::string::npos) << status;
    EXPECT_EQ(Get(a), "{\"a\": 1}\n");
    EXPECT_FALSE(journal.CanUndo());
}
