// Joining maps: which cells a click means, and the lines of connections.txt.
#include "WarpEditor.hpp"
#include "ContentTools.hpp"
#include "MapFixture.hpp"

namespace {

// The map R (5 x 3), floor everywhere; the Box (7) is solid.
//   -1 -1 990 -1 -1
//   -1 -1  -1 -1 999
//    7 -1  -1 -1 -1
class WarpEditorTest : public ::testing::Test {
protected:
    void SetUp() override {
        f.Map("R", "0,0,0,0,0\n0,0,0,0,0\n0,0,0,0,0\n", "-1,-1,990,-1,-1\n-1,-1,-1,-1,999\n7,-1,-1,-1,-1\n");
        f.Connections("");
        f.Build("R");
        layers = MapPreview::ReadLayers("R", f.catalog);
    }
    WarpEnd At(int x, int y, const std::vector<ContentTools::Warp>& warps = {}) {
        return WarpEditor::EndAt("R", layers, f.catalog, warps, {x, y});
    }
    Fixture f;
    MapPreview::MapLayers layers;
};

}  // namespace

TEST_F(WarpEditorTest, ADoorMeansTheCellInFrontOfIt) {
    const WarpEnd e = At(2, 0);
    EXPECT_EQ(e.problem, "");
    EXPECT_EQ(e.door, glm::ivec2(2, 0));
    EXPECT_EQ(e.stand, glm::ivec2(2, 1));   // below comes first
    EXPECT_FALSE(e.newDoor);
}

TEST_F(WarpEditorTest, TheCellNextToADoorMeansThatDoor) {
    const WarpEnd e = At(1, 0);
    EXPECT_EQ(e.door, glm::ivec2(2, 0));
    EXPECT_EQ(e.stand, glm::ivec2(1, 0));
    EXPECT_FALSE(e.newDoor);
}

TEST_F(WarpEditorTest, AnywhereElseGetsANewDoor) {
    const WarpEnd wall = At(4, 1);
    EXPECT_TRUE(wall.newDoor);
    EXPECT_EQ(wall.door, glm::ivec2(4, 1));
    EXPECT_EQ(wall.stand, glm::ivec2(4, 2));
    const WarpEnd edge = At(3, 2);   // nothing below it
    EXPECT_TRUE(edge.newDoor);
    EXPECT_EQ(edge.stand, glm::ivec2(3, 1));
}

TEST_F(WarpEditorTest, WhyAClickCantBeAWarp) {
    EXPECT_NE(At(0, 2).problem.find("BOX"), std::string::npos) << At(0, 2).problem;
    EXPECT_NE(At(9, 9).problem.find("outside"), std::string::npos);
    const std::vector<ContentTools::Warp> warps = {{1, "R", 2, 1, "X", 0, 0}};
    EXPECT_NE(At(2, 0, warps).problem.find("already"), std::string::npos) << At(2, 0, warps).problem;
    f.Map("R", "0,-1\n", "-1,-1\n");
    layers = MapPreview::ReadLayers("R", f.catalog);
    EXPECT_NE(At(0, 0).problem.find("stand"), std::string::npos) << At(0, 0).problem;
}

TEST_F(WarpEditorTest, ALandingIsAnyCellThePlayerCanStandOn) {
    const WarpEnd e = WarpEditor::LandingAt("R", layers, f.catalog, {3, 1});
    EXPECT_EQ(e.problem, "");
    EXPECT_EQ(e.stand, glm::ivec2(3, 1));
    EXPECT_NE(WarpEditor::LandingAt("R", layers, f.catalog, {4, 1}).problem, "");
}

TEST_F(WarpEditorTest, LinesAreAddedAtTheEndInTheFilesStyle) {
    const WarpEnd a{"A", {1, 2}}, b{"B", {3, 4}};
    EXPECT_EQ(WarpEditor::Add("X 0 0 -> T 1 1", a, b, true), "X 0 0 -> T 1 1\nA 1 2 -> B 3 4\nB 3 4 -> A 1 2\n");
    EXPECT_EQ(WarpEditor::Add("X 0 0 -> T 1 1\r\n", a, b, false), "X 0 0 -> T 1 1\r\nA 1 2 -> B 3 4\r\n");
    EXPECT_EQ(WarpEditor::Add("", a, b, false), "A 1 2 -> B 3 4\n");
}

TEST_F(WarpEditorTest, RemovingAWarpTakesItsWayBack) {
    const std::string text = "// doors\nA 1 2 -> B 3 4\nC 0 0 -> A 1 2\nB 3 4 -> A 1 2 // back\n";
    std::string out;
    ASSERT_TRUE(WarpEditor::Remove(text, {2, "A", 1, 2, "B", 3, 4}, out));
    EXPECT_EQ(out, "// doors\nC 0 0 -> A 1 2\n");
    EXPECT_FALSE(WarpEditor::Remove(text, {2, "A", 9, 9, "B", 3, 4}, out));   // the file changed
}
