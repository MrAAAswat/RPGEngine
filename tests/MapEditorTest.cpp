// What a click in the map editor changes, and what it refuses.
#include "MapEditor.hpp"
#include "MapFixture.hpp"

namespace {

using Cells = std::vector<glm::ivec2>;
using Changes = std::vector<CellChange>;

// 20 and 21 are solid and cover 3x3 cells around their own; 22 is a doormat.
class MapEditorTest : public ::testing::Test {
protected:
    void SetUp() override {
        f.Data("props.json", R"({"props": [
            {"id": 20, "comment": "TABLE", "textures": ["Big.png"], "zIndex": 0.8, "dynamicZ": true, "walkable": false},
            {"id": 21, "comment": "Tall tree", "textures": ["Big.png"], "zIndex": 0.8, "dynamicZ": true, "walkable": false},
            {"id": 22, "comment": "MAT", "textures": ["Small.png"], "zIndex": 0.3, "dynamicZ": false, "walkable": true},
            {"id": 24, "comment": "SIGN", "textures": [], "walkable": false},
            {"id": 990, "comment": "DOOR", "walkable": false},
            {"id": 999, "comment": "WALL", "walkable": false}]})");
        f.images.sizes[f.Root() + "/props/Big.png"] = {48, 48};
        f.images.sizes[f.Root() + "/props/Small.png"] = {16, 16};
        f.Connections("M 1 3 -> X 1 1\nX 1 1 -> M 5 1\n");
        scene = Props("-1,999, -1, -1, -1, -1, -1\n"
                      "-1,999, -1,999, -1, -1, -1\n"
                      "-1, -1, 20, -1, 21, -1, -1\n"
                      "-1, -1,300, -1, -1, -1, -1\n"
                      "-1, -1, -1, -1, -1, -1,990\n");
    }
    Scene Props(const std::string& props) {
        f.Map("M", "0,0,0,0,0,0,0\n0,0,0,0,0,0,0\n0,0,0,0,0,0,0\n0,0,0,0,0,0,0\n0,0,0,0,0,0,0\n", props);
        return f.Build("M");
    }
    void Refuses(const MapEdit& edit, const std::string& why) {
        EXPECT_TRUE(edit.cells.empty());
        EXPECT_NE(edit.message.find(why), std::string::npos) << edit.message;
    }
    void Says(const MapEdit& edit, const std::string& text) {
        EXPECT_NE(edit.message.find(text), std::string::npos) << edit.message;
    }
    Fixture f;
    Scene scene;
};

std::vector<int> Ids(const std::vector<const CatalogEntry*>& entries) {
    std::vector<int> ids;
    for (const auto* e : entries) ids.push_back(e->id);
    return ids;
}

}  // namespace

TEST_F(MapEditorTest, TheListHasThePropsButNotTheWall) {
    EXPECT_EQ(Ids(MapEditor::Placeable(f.catalog, "")), (std::vector<int>{20, 21, 22, 24, 990}));
    EXPECT_EQ(Ids(MapEditor::Placeable(f.catalog, "TREE")), (std::vector<int>{21}));
    EXPECT_EQ(Ids(MapEditor::Placeable(f.catalog, "big")), (std::vector<int>{20, 21}));   // the image's name
    EXPECT_EQ(Ids(MapEditor::Placeable(f.catalog, "99")), (std::vector<int>{990}));
    EXPECT_TRUE(MapEditor::Placeable(f.catalog, "nothing").empty());
}

TEST_F(MapEditorTest, PlacesOnAnEmptyCell) {
    const MapEdit edit = MapEditor::Place(scene, f.catalog, 20, 6, 0);
    EXPECT_EQ(edit.cells, (Changes{{6, 0, 20}}));
    Says(edit, "20 TABLE at 6,0");
}

TEST_F(MapEditorTest, PlacingNeverReplacesSomething) {
    Refuses(MapEditor::Place(scene, f.catalog, 22, 2, 2), "2,2 holds 20 TABLE");
    Refuses(MapEditor::Place(scene, f.catalog, 20, 2, 3), "2,3 holds 300 Card");
    Refuses(MapEditor::Place(scene, f.catalog, 20, 7, 0), "outside");
    Refuses(MapEditor::Place(scene, f.catalog, 20, -1, 0), "outside");
}

TEST_F(MapEditorTest, OnlyASolidPropMayReplaceAWall) {
    EXPECT_EQ(MapEditor::Place(scene, f.catalog, 20, 1, 0).cells, (Changes{{1, 0, 20}}));
    Refuses(MapEditor::Place(scene, f.catalog, 22, 1, 0), "1,0 holds");
}

TEST_F(MapEditorTest, SolidPropsStayOffWarpCells) {
    Refuses(MapEditor::Place(scene, f.catalog, 20, 1, 3), "warp");   // starts here
    Refuses(MapEditor::Place(scene, f.catalog, 990, 5, 1), "warp");  // lands here
    EXPECT_EQ(MapEditor::Place(scene, f.catalog, 22, 1, 3).cells, (Changes{{1, 3, 22}}));   // a mat is fine
}

TEST_F(MapEditorTest, AWallStrokeFillsEmptyCellsOnly) {
    const MapEdit edit = MapEditor::PaintWalls(scene, {{0, 2}, {1, 2}, {1, 2}, {2, 2}, {3, 2}, {9, 9}});
    EXPECT_EQ(edit.cells, (Changes{{0, 2, 999}, {1, 2, 999}, {3, 2, 999}}));
    Says(edit, "3 walls");
    const MapEdit warp = MapEditor::PaintWalls(scene, {{0, 3}, {1, 3}});
    EXPECT_EQ(warp.cells, (Changes{{0, 3, 999}}));
    Says(warp, "1,3 left open for a warp");
}

TEST_F(MapEditorTest, AStrokeThatStartsOnAWallRemovesWallsOnly) {
    const MapEdit edit = MapEditor::PaintWalls(scene, {{1, 1}, {2, 1}, {3, 1}, {4, 2}});
    EXPECT_EQ(edit.cells, (Changes{{1, 1, -1}, {3, 1, -1}}));
    Says(edit, "removed 2 walls");
}

TEST_F(MapEditorTest, AStrokeOverOccupiedCellsDoesNothing) {
    Refuses(MapEditor::PaintWalls(scene, {{2, 2}}), "empty cells");
    Refuses(MapEditor::PaintWalls(scene, {}), "");
}

TEST_F(MapEditorTest, PickingGoesFromTheFrontToTheBackAndAround) {
    // Both props cover 3,1; 3,1 itself holds a wall.
    const Cells found = MapEditor::Pick(scene, 3, 1);
    ASSERT_EQ(found.size(), 3u);
    EXPECT_EQ(found[2], glm::ivec2(3, 1));
    const glm::ivec2 none(-1, -1);
    EXPECT_EQ(MapEditor::PickNext(scene, 3, 1, none), found[0]);
    EXPECT_EQ(MapEditor::PickNext(scene, 3, 1, found[0]), found[1]);
    EXPECT_EQ(MapEditor::PickNext(scene, 3, 1, found[2]), found[0]);
    EXPECT_EQ(MapEditor::PickNext(scene, 6, 4, none), glm::ivec2(6, 4));   // the invisible door
    EXPECT_EQ(MapEditor::PickNext(scene, 0, 0, none), none);
    EXPECT_EQ(MapEditor::PickNext(scene, 50, 0, none), none);
}

TEST_F(MapEditorTest, OwnWallsAreUnderNoOtherProp) {
    const MapEditor::Walls walls = MapEditor::WallsUnder(scene, 2, 2);
    EXPECT_EQ(walls.own, (Cells{{1, 1}}));      // 1,0 isn't under it
    EXPECT_EQ(walls.shared, (Cells{{3, 1}}));
    EXPECT_TRUE(MapEditor::WallsUnder(scene, 1, 1).own.empty());   // a wall has no walls
}

TEST_F(MapEditorTest, WallGreenFillsWhatCanBeWalkedOnButNotWarps) {
    const MapEdit edit = MapEditor::WallGreen(scene, f.catalog, 2, 2);
    EXPECT_EQ(edit.cells, (Changes{{2, 1, 999}, {1, 2, 999}, {3, 2, 999}, {3, 3, 999}}));
    Says(edit, "1,3 left open for a warp");
    Refuses(MapEditor::WallGreen(scene, f.catalog, 6, 4), "no walkable cells");
}

TEST_F(MapEditorTest, DeletingTakesTheOwnWallsAndNamesWhatStays) {
    const MapEdit all = MapEditor::Delete(scene, f.catalog, 2, 2, true);
    EXPECT_EQ(all.cells, (Changes{{2, 2, -1}, {1, 1, -1}}));
    Says(all, "20 TABLE at 2,2 and its wall");
    Says(all, "300 Card at 2,3 stays");
    EXPECT_EQ(MapEditor::Delete(scene, f.catalog, 2, 2, false).cells, (Changes{{2, 2, -1}}));
    EXPECT_EQ(MapEditor::Delete(scene, f.catalog, 6, 4, true).cells, (Changes{{6, 4, -1}}));
    Refuses(MapEditor::Delete(scene, f.catalog, 0, 0, true), "nothing");
}

TEST_F(MapEditorTest, DeletingSaysIfACellUnderAnotherPropOpens) {
    scene = Props("-1,-1,-1,-1,-1,-1,-1\n-1,-1,-1,-1,-1,-1,-1\n-1,-1,20,21,-1,-1,-1\n-1,-1,-1,-1,-1,-1,-1\n-1,-1,-1,-1,-1,-1,-1\n");
    Says(MapEditor::Delete(scene, f.catalog, 2, 2, true), "2,2, under 21 Tall tree, can now be walked on");
    EXPECT_EQ(MapEditor::Delete(Props("-1,-1,-1,-1,-1,-1,-1\n-1,-1,-1,-1,-1,-1,-1\n-1,-1,20,-1,-1,-1,-1\n-1,-1,-1,-1,-1,-1,-1\n-1,-1,-1,-1,-1,-1,-1\n"),
                                f.catalog, 2, 2, true).message.find("walked on"), std::string::npos);
}
