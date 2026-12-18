// New maps: two layers of the same size, and nothing that exists is replaced.
#include "MapFixture.hpp"
#include "NewMap.hpp"
#include "SafeFile.hpp"

namespace {

class NewMapTest : public ::testing::Test {
protected:
    void SetUp() override { f.Build("X"); }   // reads the catalog
    std::string Problem(const std::string& name, int w = 3, int h = 2, int tile = 0) {
        return NewMaps::Problem({name, w, h, tile}, f.catalog);
    }
    Fixture f;
    std::string error, bytes;
};

}  // namespace

TEST_F(NewMapTest, MakesBothLayers) {
    ASSERT_EQ(Problem("Study"), "");
    ASSERT_TRUE(NewMaps::Create({"Study", 3, 2, 0}, f.catalog, error)) << error;
    ASSERT_TRUE(SafeFile::Read(f.Root() + "/maps/Study_ground.csv", bytes));
    EXPECT_EQ(bytes, "  0,  0,  0\n  0,  0,  0\n");
    ASSERT_TRUE(SafeFile::Read(f.PropsCsv("Study"), bytes));
    EXPECT_EQ(bytes, " -1, -1, -1\n -1, -1, -1\n");
    EXPECT_TRUE(MapPreview::ReadLayers("Study", f.catalog).sound);
    EXPECT_TRUE(f.Build("Study").diagnostics.empty());
}

TEST_F(NewMapTest, NamesAreLettersDigitsAndUnderscores) {
    for (const char* good : {"Study", "Floor2", "back_room", "A"}) EXPECT_EQ(Problem(good), "") << good;
    for (const char* bad : {"", "two words", "2nd", "a/b", "..", "a.b", "caf\xC3\xA9", "_x"})
        EXPECT_NE(Problem(bad).find("name"), std::string::npos) << bad;
    EXPECT_NE(Problem(std::string(60, 'a')), "");
    EXPECT_NE(Problem("GENERATED_X"), "");   // MapGenerator's
}

TEST_F(NewMapTest, AnExistingMapIsNeverReplaced) {
    EXPECT_NE(Problem("X").find("already"), std::string::npos);
    EXPECT_NE(Problem("x").find("already"), std::string::npos);   // the same file on Windows
    std::ofstream(f.PropsCsv("Half")) << "mine";                  // only one of the two files
    EXPECT_FALSE(NewMaps::Create({"Half", 3, 2, 0}, f.catalog, error));
    EXPECT_NE(error, "");
    ASSERT_TRUE(SafeFile::Read(f.PropsCsv("Half"), bytes));
    EXPECT_EQ(bytes, "mine");
    EXPECT_FALSE(std::filesystem::exists(f.Root() + "/maps/Half_ground.csv"));
}

TEST_F(NewMapTest, SizeAndTileAreChecked) {
    EXPECT_NE(Problem("A", 0, 5), "");
    EXPECT_NE(Problem("A", 5, 201), "");
    EXPECT_EQ(Problem("A", 200, 1), "");
    EXPECT_NE(Problem("A", 5, 5, 77), "");
}
