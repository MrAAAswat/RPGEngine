// A CSV layer being edited: only the changed fields' characters change, every
// change is on disk at once, and nothing that was changed outside is overwritten.
#include "MapDocument.hpp"
#include "MapFixture.hpp"
#include "ResourcePaths.hpp"

namespace fs = std::filesystem;
using SafeFile::Result;

namespace {

class MapDocumentTest : public ::testing::Test {
protected:
    MapDocument Open(const std::string& text) {
        Outside(text);
        MapDocument doc;
        EXPECT_TRUE(doc.Load(path));
        return doc;
    }
    void Outside(const std::string& text) const { std::ofstream(fs::u8path(path), std::ios::binary) << text; }
    std::string OnDisk() const {
        std::string bytes;
        EXPECT_TRUE(SafeFile::Read(path, bytes));
        return bytes;
    }
    Fixture f;
    std::string path = f.PropsCsv("D"), error, what;
};

}  // namespace

TEST_F(MapDocumentTest, AChangeTouchesOnlyItsField) {
    MapDocument doc = Open(" -1,   7, -1\r\n103, -1 ,999,\r\n");
    EXPECT_EQ(doc.Apply({{1, 0, 999}, {0, 1, -1}, {1, 1, 24}}, "x", error), Result::DONE);
    EXPECT_EQ(OnDisk(), " -1, 999, -1\r\n -1, 24 ,999,\r\n");
    EXPECT_EQ(doc.Cells(), (MapLayer{{-1, 999, -1}, {-1, 24, 999}}));
}

TEST_F(MapDocumentTest, AWiderNumberMakesItsFieldWider) {
    MapDocument doc = Open("-1,7");
    EXPECT_EQ(doc.Apply({{1, 0, 1234}}, "x", error), Result::DONE);
    EXPECT_EQ(OnDisk(), "-1,1234");
}

TEST_F(MapDocumentTest, UndoAndRedoGiveTheExactText) {
    const std::string first = "-1, 7\n-1,-1\n";
    MapDocument doc = Open(first);
    EXPECT_FALSE(doc.CanUndo());
    doc.Apply({{1, 0, 999}}, "one", error);
    const std::string second = OnDisk();
    doc.Apply({{0, 1, 24}}, "two", error);
    const std::string third = OnDisk();

    EXPECT_EQ(doc.Undo(what, error), Result::DONE);
    EXPECT_EQ(what, "two");
    EXPECT_EQ(OnDisk(), second);
    EXPECT_EQ(doc.Undo(what, error), Result::DONE);
    EXPECT_EQ(OnDisk(), first);
    EXPECT_FALSE(doc.CanUndo());
    EXPECT_EQ(doc.Redo(what, error), Result::DONE);
    EXPECT_EQ(what, "one");
    doc.Redo(what, error);
    EXPECT_EQ(OnDisk(), third);
    EXPECT_FALSE(doc.CanRedo());
    EXPECT_EQ(doc.UndoAll(error), Result::DONE);
    EXPECT_EQ(OnDisk(), first);
    EXPECT_TRUE(doc.CanRedo());
}

TEST_F(MapDocumentTest, ANewChangeEndsRedo) {
    MapDocument doc = Open("-1,-1\n");
    doc.Apply({{0, 0, 7}}, "one", error);
    doc.Undo(what, error);
    doc.Apply({{1, 0, 8}}, "two", error);
    EXPECT_FALSE(doc.CanRedo());
    EXPECT_EQ(OnDisk(), "-1, 8\n");
}

TEST_F(MapDocumentTest, NothingToChangeIsNotAStep) {
    MapDocument doc = Open("-1,7\n");
    EXPECT_EQ(doc.Apply({{1, 0, 7}, {5, 0, 7}, {0, 9, 7}, {-1, 0, 7}}, "x", error), Result::DONE);
    EXPECT_FALSE(doc.CanUndo());
    EXPECT_EQ(OnDisk(), "-1,7\n");
}

TEST_F(MapDocumentTest, AnOutsideChangeIsNeverOverwritten) {
    MapDocument doc = Open("-1,-1\n");
    doc.Apply({{0, 0, 7}}, "one", error);
    Outside("-1,55\n");
    const std::string text = doc.Text();
    EXPECT_EQ(doc.Apply({{0, 0, 8}}, "two", error), Result::CHANGED);
    EXPECT_EQ(doc.Undo(what, error), Result::CHANGED);
    EXPECT_EQ(doc.UndoAll(error), Result::CHANGED);
    EXPECT_EQ(OnDisk(), "-1,55\n");
    EXPECT_EQ(doc.Text(), text);
    EXPECT_TRUE(doc.CanUndo());

    EXPECT_TRUE(doc.ReloadIfChanged());
    EXPECT_EQ(doc.Cells(), (MapLayer{{-1, 55}}));
    EXPECT_FALSE(doc.CanUndo());
    EXPECT_FALSE(doc.ReloadIfChanged());
}

TEST_F(MapDocumentTest, AFailedWriteLeavesTheDocumentAsItWas) {
    MapDocument doc = Open("-1,-1\n");
    fs::create_directories(fs::u8path(path + ".tmp"));   // the temporary file can't be made
    EXPECT_EQ(doc.Apply({{0, 0, 7}}, "one", error), Result::FAILED);
    EXPECT_NE(error, "");
    EXPECT_EQ(doc.Text(), "-1,-1\n");
    EXPECT_FALSE(doc.CanUndo());
    EXPECT_EQ(OnDisk(), "-1,-1\n");
}

TEST_F(MapDocumentTest, AMissingFileIsNotADocument) {
    MapDocument doc;
    EXPECT_FALSE(doc.Load(path));
}

TEST_F(MapDocumentTest, EveryRealLayerKeepsItsBytes) {
    int layers = 0;
    for (const auto& entry : fs::directory_iterator(fs::u8path(ResourcePath("/maps")))) {
        if (entry.path().extension() != ".csv") continue;
        SCOPED_TRACE(entry.path().filename().u8string());
        ++layers;
        std::string bytes;
        ASSERT_TRUE(SafeFile::Read(entry.path().u8string(), bytes));
        MapDocument doc = Open(bytes);
        EXPECT_EQ(doc.Text(), bytes);
        std::vector<MapGrid::CsvProblem> problems;
        EXPECT_EQ(doc.Cells(), MapGrid::LoadCsvChecked(path, problems));
        ASSERT_FALSE(doc.Cells().empty());

        const int y = static_cast<int>(doc.Cells().size()) - 1, x = static_cast<int>(doc.Cells()[y].size()) - 1;
        MapLayer expected = doc.Cells();
        expected[y][x] = 7777;
        ASSERT_EQ(doc.Apply({{x, y, 7777}}, "x", error), Result::DONE);
        EXPECT_EQ(doc.Cells(), expected);
        EXPECT_EQ(doc.Undo(what, error), Result::DONE);
        EXPECT_EQ(OnDisk(), bytes);
    }
    EXPECT_GT(layers, 20);
}

TEST_F(MapDocumentTest, GrowingKeepsTheOldText) {
    MapDocument doc = Open(" -1,  7\r\n103, -1");
    EXPECT_EQ(doc.Apply({{0, 0, 5}, {3, 3, 8}}, "grow", error, {1, 1, 1, 1}), Result::DONE);
    EXPECT_EQ(OnDisk(), "  5, -1, -1, -1\r\n -1, -1,  7, -1\r\n -1,103, -1, -1\r\n -1, -1, -1,  8");
    doc.Apply({{1, 1, 9}}, "then", error);
    EXPECT_EQ(doc.Undo(what, error), Result::DONE);
    EXPECT_EQ(doc.Undo(what, error), Result::DONE);
    EXPECT_EQ(what, "grow");
    EXPECT_EQ(OnDisk(), " -1,  7\r\n103, -1");
    EXPECT_EQ(doc.Redo(what, error), Result::DONE);
    EXPECT_EQ(doc.Redo(what, error), Result::DONE);
    ASSERT_EQ(doc.Cells().size(), 4u);
    EXPECT_EQ(doc.Cells()[1], (std::vector<int>{-1, 9, 7, -1}));
    EXPECT_EQ(doc.UndoAll(error), Result::DONE);
    EXPECT_EQ(OnDisk(), " -1,  7\r\n103, -1");
}

TEST_F(MapDocumentTest, GrowingSkipsTrailingCommasAndBlankLines) {
    MapDocument doc = Open("1,2,\n3,4,\n\n");
    EXPECT_EQ(doc.Apply({}, "grow", error, {0, 0, 1, 1}), Result::DONE);   // growing alone is a change
    EXPECT_EQ(doc.Cells(), (MapLayer{{1, 2, -1}, {3, 4, -1}, {-1, -1, -1}}));
    EXPECT_TRUE(doc.CanUndo());
}

TEST_F(MapDocumentTest, AGrowthThatCantBeWrittenLeavesTheDocument) {
    MapDocument doc = Open("1,2\n");
    Outside("1,3\n");
    EXPECT_EQ(doc.Apply({{2, 0, 5}}, "grow", error, {0, 0, 1, 0}), Result::CHANGED);
    EXPECT_EQ(doc.Text(), "1,2\n");
    EXPECT_EQ(doc.Cells(), (MapLayer{{1, 2}}));
    EXPECT_FALSE(doc.CanUndo());
}
