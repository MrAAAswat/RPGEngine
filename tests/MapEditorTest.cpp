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

TEST_F(MapEditorTest, TheListHasThePropsNpcsAndItemsButNotTheWall) {
    EXPECT_EQ(Ids(MapEditor::Placeable(f.catalog, "")), (std::vector<int>{20, 21, 22, 24, 103, 104, 105, 300, 990}));
    EXPECT_EQ(Ids(MapEditor::Placeable(f.catalog, "chief")), (std::vector<int>{103, 104}));   // the NPCs' image
    EXPECT_EQ(Ids(MapEditor::Placeable(f.catalog, "card")), (std::vector<int>{300}));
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

TEST_F(MapEditorTest, NpcsAndItemsArePlacedLikeProps) {
    EXPECT_EQ(MapEditor::Place(scene, f.catalog, 103, 6, 0).cells, (Changes{{6, 0, 103}}));
    EXPECT_EQ(MapEditor::Place(scene, f.catalog, 300, 6, 0).cells, (Changes{{6, 0, 300}}));
    Refuses(MapEditor::Place(scene, f.catalog, 103, 1, 3), "warp");   // an NPC blocks its cell
    Refuses(MapEditor::Place(scene, f.catalog, 103, 2, 3), "2,3 holds 300 Card");
    Refuses(MapEditor::Place(scene, f.catalog, 0, 6, 0), "isn't a prop, an NPC or an item");   // a ground tile's id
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

// ---- Moving ----

TEST_F(MapEditorTest, MovingTakesItsOwnWallsByTheSameStep) {
    // 20's own wall at 1,1 lands on 2,2, the cell 20 leaves.
    const MapEdit edit = MapEditor::Move(scene, f.catalog, {2, 2}, {3, 3}, true);
    EXPECT_EQ(edit.cells, (Changes{{1, 1, -1}, {2, 2, 999}, {3, 3, 20}}));
    Says(edit, "moved 20 TABLE from 2,2 to 3,3 with its wall");
    EXPECT_EQ(MapEditor::Move(scene, f.catalog, {2, 2}, {3, 3}, false).cells, (Changes{{2, 2, -1}, {3, 3, 20}}));
}

TEST_F(MapEditorTest, MovingFollowsTheRulesOfPlacing) {
    Refuses(MapEditor::Move(scene, f.catalog, {2, 2}, {2, 3}, true), "2,3 holds 300 Card");
    Refuses(MapEditor::Move(scene, f.catalog, {2, 2}, {7, 2}, true), "outside");
    Refuses(MapEditor::Move(scene, f.catalog, {2, 2}, {1, 3}, false), "a warp uses 1,3");
    Refuses(MapEditor::Move(scene, f.catalog, {0, 0}, {0, 1}, true), "nothing to move");
    EXPECT_EQ(MapEditor::Move(scene, f.catalog, {4, 2}, {1, 0}, true).cells, (Changes{{4, 2, -1}, {1, 0, 21}}));   // solid, onto a wall
    EXPECT_EQ(MapEditor::Move(scene, f.catalog, {2, 3}, {0, 4}, true).cells, (Changes{{2, 3, -1}, {0, 4, 300}}));   // an item
    const MapEdit same = MapEditor::Move(scene, f.catalog, {2, 2}, {2, 2}, true);
    EXPECT_TRUE(same.cells.empty());
    EXPECT_TRUE(same.message.empty());
}

TEST_F(MapEditorTest, MovingWallsStayOffPropsAndWarps) {
    Refuses(MapEditor::Move(scene, f.catalog, {2, 2}, {3, 4}, true), "its wall at 1,1 would land on 300 Card at 2,3");
    Refuses(MapEditor::Move(scene, f.catalog, {2, 2}, {0, 2}, true), "its wall at 1,1 would go outside the map");
    const MapEdit edit = MapEditor::Move(scene, f.catalog, {2, 2}, {2, 4}, true);   // the wall would be on the warp at 1,3
    EXPECT_EQ(edit.cells, (Changes{{1, 1, -1}, {2, 2, -1}, {2, 4, 20}}));
    Says(edit, "1,3 left open for a warp");
}

TEST_F(MapEditorTest, APatrollingNpcsCellsDontMoveWithIt) {
    f.Data("npcs.json", R"({"npcs": [
        {"id": 105, "texture": "Chief", "movement": {"type": "PATROL", "patrolPoints": [{"x": 0, "y": 0}, {"x": 0, "y": 4}]}},
        {"id": 106, "texture": "Chief", "movement": {"type": "WANDER"}}]})");
    scene = Props("105,106,-1,-1,-1,-1,-1\n-1,-1,-1,-1,-1,-1,-1\n-1,-1,-1,-1,-1,-1,-1\n-1,-1,-1,-1,-1,-1,-1\n-1,-1,-1,-1,-1,-1,-1\n");
    const MapEdit patrol = MapEditor::Move(scene, f.catalog, {0, 0}, {0, 1}, true);
    EXPECT_EQ(patrol.cells, (Changes{{0, 0, -1}, {0, 1, 105}}));
    Says(patrol, "its patrol cells in npcs.json stay where they were");
    EXPECT_EQ(MapEditor::Move(scene, f.catalog, {1, 0}, {1, 1}, true).message.find("patrol"), std::string::npos);
}

TEST_F(MapEditorTest, NpcNotesSayWhereElseThePersonStands) {
    const CatalogEntry* npc = f.catalog.Find(103, false);
    const std::string twice = MapEditor::NpcNote(npc, {"NTUT 12,54"}, false);
    EXPECT_NE(twice.find("also stands at NTUT 12,54"), std::string::npos) << twice;
    EXPECT_NE(twice.find("in 2 places"), std::string::npos) << twice;
    const std::string three = MapEditor::NpcNote(npc, {"A 1,1", "B 2,2"}, false);
    EXPECT_NE(three.find("A 1,1 and B 2,2"), std::string::npos) << three;
    EXPECT_EQ(MapEditor::NpcNote(npc, {}, false), "");
    EXPECT_NE(MapEditor::NpcNote(npc, {}, true).find("gone from the game"), std::string::npos);
    EXPECT_EQ(MapEditor::NpcNote(npc, {"NTUT 12,54"}, true), "");   // it still stands there
    EXPECT_EQ(MapEditor::NpcNote(f.catalog.Find(20, false), {}, true), "");   // not an NPC
    EXPECT_EQ(MapEditor::NpcNote(nullptr, {}, true), "");
}

// ---- The palette ----

TEST_F(MapEditorTest, ThePaletteHasATabForEachKindByName) {
    using MapEditor::PaletteTab;
    // TABLE and MAT are written like constants: their pictures name them. The wall has its own tool.
    EXPECT_EQ(Ids(MapEditor::Palette(f.catalog, PaletteTab::PROPS, "")), (std::vector<int>{20, 990, 24, 22, 21}));
    EXPECT_EQ(MapEditor::DisplayName(*f.catalog.Find(20, false)), "Big");
    EXPECT_EQ(MapEditor::DisplayName(*f.catalog.Find(21, false)), "Tall tree");   // a person wrote it
    EXPECT_EQ(MapEditor::DisplayName(*f.catalog.Find(990, false)), "Door");
    EXPECT_EQ(Ids(MapEditor::Palette(f.catalog, PaletteTab::PEOPLE, "")), (std::vector<int>{103, 104, 105}));
    EXPECT_EQ(MapEditor::DisplayName(*f.catalog.Find(105, false)), "Foo");   // no name: their picture's
    EXPECT_EQ(Ids(MapEditor::Palette(f.catalog, PaletteTab::ITEMS, "")), (std::vector<int>{300}));
    EXPECT_EQ(Ids(MapEditor::Palette(f.catalog, PaletteTab::TILES, "")), (std::vector<int>{0}));
    EXPECT_EQ(MapEditor::DisplayName(*f.catalog.Find(0, true)), "Grass 1");
    EXPECT_EQ(Ids(MapEditor::Palette(f.catalog, PaletteTab::PROPS, "tall")), (std::vector<int>{21}));
    EXPECT_EQ(Ids(MapEditor::Palette(f.catalog, PaletteTab::PEOPLE, "card")), (std::vector<int>{}));   // the item's tab
    EXPECT_EQ(MapEditor::TabOf(*f.catalog.Find(300, false)), PaletteTab::ITEMS);
    EXPECT_STREQ(MapEditor::TabName(PaletteTab::PEOPLE), "People");
}

TEST(MapEditorWords, FileNamesBecomeWords) {
    EXPECT_EQ(MapEditor::Words("FilingCabinet.png"), "Filing cabinet");
    EXPECT_EQ(MapEditor::Words("NTUT_Ball.png"), "NTUT ball");
    EXPECT_EQ(MapEditor::Words("NTUTBall"), "NTUT ball");
    EXPECT_EQ(MapEditor::Words("Water1.png"), "Water 1");
    EXPECT_EQ(MapEditor::Words("oak-lab floor.PNG"), "Oak lab floor");
    EXPECT_EQ(MapEditor::Words("LAMP.png"), "LAMP");
    EXPECT_EQ(MapEditor::Words("TA0"), "TA0");   // a name and its number
    EXPECT_EQ(MapEditor::Words("ComputerChairBack.png"), "Computer chair back");
    EXPECT_EQ(MapEditor::Words(""), "");
}

// ---- Many things at once ----

TEST_F(MapEditorTest, ARectangleSelectsWhatItHolds) {
    EXPECT_EQ(MapEditor::InRect(scene, {3, 3}, {0, 0}), (Cells{{1, 0}, {1, 1}, {3, 1}, {2, 2}, {2, 3}}));   // any two corners
    EXPECT_EQ(MapEditor::InRect(scene, {-5, -5}, {50, 50}).size(), 7u);                                // cut to the map
    EXPECT_TRUE(MapEditor::InRect(scene, {5, 3}, {5, 3}).empty());
    // 3,1 is under both props: theirs when both go, nobody's own when one does.
    EXPECT_EQ(MapEditor::OwnWalls(scene, {{2, 2}, {4, 2}}), (Cells{{1, 1}, {3, 1}}));
    EXPECT_EQ(MapEditor::OwnWalls(scene, {{2, 2}}), MapEditor::WallsUnder(scene, 2, 2).own);
}

TEST_F(MapEditorTest, MoveManyIsOneStep) {
    // Both props and the card a cell down, with the walls under them: one edit, every cell in it.
    const MapEdit edit = MapEditor::MoveMany(scene, f.catalog, {{2, 2}, {4, 2}, {2, 3}}, {0, 1}, true);
    EXPECT_EQ(edit.cells, (Changes{{2, 2, -1}, {4, 2, -1}, {2, 3, 20}, {1, 1, -1}, {3, 1, -1}, {4, 3, 21}, {2, 4, 300}, {1, 2, 999}, {3, 2, 999}}));
    Says(edit, "moved 3 things and 2 walls 1 cell down");
    // One that can't go stops them all.
    Refuses(MapEditor::MoveMany(scene, f.catalog, {{2, 2}, {4, 2}}, {0, 1}, false), "20 TABLE at 2,2 would land on 300 Card at 2,3");
    Refuses(MapEditor::MoveMany(scene, f.catalog, {{2, 2}, {4, 2}}, {3, 0}, false), "21 Tall tree at 4,2 would go outside the map");
    Refuses(MapEditor::MoveMany(scene, f.catalog, {{4, 2}, {2, 3}}, {-1, 0}, false), "a warp uses 1,3, and 300 Card at 2,3 would block it");
    // Walls stay off warps; the rest goes.
    const MapEdit walls = MapEditor::MoveMany(scene, f.catalog, {{1, 0}, {1, 1}}, {0, 2}, false);
    EXPECT_EQ(walls.cells, (Changes{{1, 0, -1}, {1, 1, -1}, {1, 2, 999}}));
    Says(walls, "moved 2 walls 2 cells down; 1,3 left open for a warp");
    EXPECT_TRUE(MapEditor::MoveMany(scene, f.catalog, {{2, 2}, {4, 2}}, {0, 0}, true).cells.empty());
    EXPECT_EQ(MapEditor::MoveMany(scene, f.catalog, {{2, 2}, {0, 0}}, {1, 1}, true).cells,
              MapEditor::Move(scene, f.catalog, {2, 2}, {3, 3}, true).cells);   // one thing: Move
    Refuses(MapEditor::MoveMany(scene, f.catalog, {{0, 0}, {5, 3}}, {1, 0}, true), "nothing to move");
}

TEST_F(MapEditorTest, DeleteManyTakesTheirOwnWalls) {
    const MapEdit edit = MapEditor::DeleteMany(scene, f.catalog, {{2, 2}, {4, 2}}, true);
    EXPECT_EQ(edit.cells, (Changes{{2, 2, -1}, {4, 2, -1}, {1, 1, -1}, {3, 1, -1}}));
    Says(edit, "deleted 2 things and 2 walls");
    EXPECT_EQ(MapEditor::DeleteMany(scene, f.catalog, {{2, 2}, {4, 2}}, false).cells, (Changes{{2, 2, -1}, {4, 2, -1}}));
    Refuses(MapEditor::DeleteMany(scene, f.catalog, {{0, 0}}, true), "nothing to delete");
}

TEST_F(MapEditorTest, StampCarriesOwnWalls) {
    const MapEditor::Clip clip = MapEditor::Copy(scene, {{2, 2}}, true);   // the table and the wall under it
    EXPECT_EQ(clip.cells, (Changes{{0, 0, 999}, {1, 1, 20}}));
    EXPECT_EQ(clip.w, 2);
    EXPECT_EQ(clip.h, 2);
    const MapEdit edit = MapEditor::Stamp(scene, f.catalog, clip, {4, 3});
    EXPECT_EQ(edit.cells, (Changes{{4, 3, 999}, {5, 4, 20}}));
    Says(edit, "pasted 1 thing and 1 wall at 4,3");
    EXPECT_EQ(MapEditor::Copy(scene, {{2, 2}}, false).cells, (Changes{{0, 0, 20}}));
    const MapEditor::Clip person{{{0, 0, 103}}, 1, 1};
    Says(MapEditor::Stamp(scene, f.catalog, person, {0, 4}), "is the same person, now in one more place");
    EXPECT_TRUE(MapEditor::Copy(scene, {{0, 0}}, true).Empty());
}

TEST_F(MapEditorTest, StampRefusesOccupiedCells) {
    const MapEditor::Clip clip = MapEditor::Copy(scene, {{2, 2}}, true);
    Refuses(MapEditor::Stamp(scene, f.catalog, clip, {1, 1}), "it can't go there: 2,2 holds 20 TABLE");   // all or nothing
    Refuses(MapEditor::Stamp(scene, f.catalog, clip, {5, 3}), "6,4 holds 990 DOOR");
    Refuses(MapEditor::Stamp(scene, f.catalog, clip, {6, 3}), "7,4 is outside the map");
    Refuses(MapEditor::Stamp(scene, f.catalog, MapEditor::Copy(scene, {{2, 2}}, false), {1, 3}), "a warp uses 1,3");
    Refuses(MapEditor::Stamp(scene, f.catalog, MapEditor::Clip{}, {0, 0}), "nothing was copied");
    const MapEdit wall = MapEditor::Stamp(scene, f.catalog, MapEditor::Clip{{{0, 0, 999}}, 1, 1}, {1, 3});
    Refuses(wall, "1,3 left open for a warp");
}

// ---- Ground ----

namespace {
// Grass 0, water 1 (can't be walked on), floor 2:
//   0,0,1,0,0,0,0
//   0,1,1,0,0,0,0     and -1 (no tile) in the last cell of each of the two rows below
class GroundTest : public MapEditorTest {
protected:
    void SetUp() override {
        MapEditorTest::SetUp();
        f.Data("tiles.json", R"({"tiles": [{"id": 2, "texture": "Floor.png", "walkable": true},
            {"id": 0, "texture": "Grass1.png", "walkable": true}, {"id": 1, "texture": "Water.png", "walkable": false}]})");
        std::string empty = "-1,-1,-1,-1,-1,-1,-1\n";
        f.Map("M", "0,0,1,0,0,0,0\n0,1,1,0,0,0,0\n0,0,1,0,0,0,-1\n0,0,1,0,0,0,-1\n0,0,1,0,0,0,0\n", empty + empty + "-1,-1,20,-1,-1,-1,-1\n" + empty + empty);
        scene = f.Build("M");
    }
};
}  // namespace

TEST_F(GroundTest, TheListHasTheTiles) {
    EXPECT_EQ(Ids(MapEditor::Tiles(f.catalog, "")), (std::vector<int>{0, 1, 2}));
    EXPECT_EQ(Ids(MapEditor::Tiles(f.catalog, "WATER")), (std::vector<int>{1}));
}

TEST_F(GroundTest, AStrokeChangesTheTilesUnderIt) {
    // Also under a prop, and where there was no tile.
    const MapEdit edit = MapEditor::PaintGround(scene, f.catalog, 2, {{2, 2}, {6, 2}, {6, 2}});
    EXPECT_TRUE(edit.ground);
    EXPECT_EQ(edit.cells, (Changes{{2, 2, 2}, {6, 2, 2}}));
    Says(edit, "2 cells");
    Says(edit, "2 Floor.png");
}

TEST_F(GroundTest, OnlyCellsThatChangeCount) {
    EXPECT_EQ(MapEditor::PaintGround(scene, f.catalog, 0, {{0, 0}, {2, 0}}).cells, (Changes{{2, 0, 0}}));
    Refuses(MapEditor::PaintGround(scene, f.catalog, 0, {{0, 0}}), "already");
    Refuses(MapEditor::PaintGround(scene, f.catalog, 77, {{0, 0}}), "77");
}

TEST_F(GroundTest, WarpCellsStayWalkable) {
    const MapEdit water = MapEditor::PaintGround(scene, f.catalog, 1, {{0, 3}, {1, 3}});   // a warp starts at 1,3
    EXPECT_EQ(water.cells, (Changes{{0, 3, 1}}));
    Says(water, "1,3 left open for a warp");
    EXPECT_EQ(MapEditor::PaintGround(scene, f.catalog, 2, {{1, 3}}).cells, (Changes{{1, 3, 2}}));
    const MapEdit none = MapEditor::PaintGround(scene, f.catalog, MapEditor::NO_TILE, {{0, 3}, {1, 3}});
    EXPECT_EQ(none.cells, (Changes{{0, 3, -1}}));
    Says(none, "no tile");
}

TEST_F(GroundTest, AnAreaIsTheSameTileSideBySide) {
    EXPECT_EQ(MapEditor::SameGround(scene, 1, 0).size(), 9u);    // the grass left of the water
    EXPECT_EQ(MapEditor::SameGround(scene, 6, 3), (Cells{{6, 2}, {6, 3}}));   // no tile, row by row
    EXPECT_TRUE(MapEditor::SameGround(scene, 7, 0).empty());
}

// ---- Growing the map (7 x 5) with the ground brush ----

namespace {
std::vector<int> Grown(const MapEdit& e) { return {e.grow.left, e.grow.top, e.grow.right, e.grow.bottom}; }
}  // namespace

TEST_F(GroundTest, ATileBeyondTheRightOrBottomMakesTheMapBigger) {
    const MapEdit edit = MapEditor::PaintGround(scene, f.catalog, 2, {{6, 4}, {7, 4}, {8, 6}}, "warps");
    EXPECT_TRUE(edit.ground);
    EXPECT_EQ(Grown(edit), (std::vector<int>{0, 0, 2, 2}));
    EXPECT_EQ(edit.cells, (Changes{{6, 4, 2}, {7, 4, 2}, {8, 6, 2}}));
    Says(edit, "the map is now 9 x 7");
    EXPECT_FALSE(MapEditor::PaintGround(scene, f.catalog, 2, {{6, 4}}).grow.Any());
}

TEST_F(GroundTest, GrowingAtTheLeftOrTopCountsCellsAnew) {
    const MapEdit edit = MapEditor::PaintGround(scene, f.catalog, 2, {{-2, 1}, {0, -1}});
    EXPECT_EQ(Grown(edit), (std::vector<int>{2, 1, 0, 0}));
    EXPECT_EQ(edit.cells, (Changes{{0, 2, 2}, {2, 0, 2}}));
    Says(edit, "9 x 6");
}

TEST_F(GroundTest, NoGrowingAtTheLeftOrTopWhenCellsAreNamed) {
    for (const glm::ivec2 c : {glm::ivec2(-1, 0), glm::ivec2(0, -1)}) {
        const MapEdit edit = MapEditor::PaintGround(scene, f.catalog, 2, {c}, "2 warps in connections.txt");
        Refuses(edit, "2 warps in connections.txt");
        EXPECT_FALSE(edit.grow.Any());
    }
}

TEST_F(GroundTest, NoTileDoesNotGrowTheMap) {
    const MapEdit edit = MapEditor::PaintGround(scene, f.catalog, MapEditor::NO_TILE, {{0, 0}, {7, 0}});
    EXPECT_FALSE(edit.grow.Any());
    EXPECT_EQ(edit.cells, (Changes{{0, 0, -1}}));
}

TEST_F(GroundTest, GrowingHasALimitAndNeedsARectangle) {
    Refuses(MapEditor::PaintGround(scene, f.catalog, 2, {{200, 0}}), "200");
    EXPECT_EQ(Grown(MapEditor::PaintGround(scene, f.catalog, 2, {{199, 0}})), (std::vector<int>{0, 0, 193, 0}));
    f.Map("M", "0,0\n0\n", "-1,-1\n-1,-1\n");
    Refuses(MapEditor::PaintGround(f.Build("M"), f.catalog, 2, {{2, 0}}), "same length");
}

TEST_F(MapEditorTest, MovingAPropATriggerNamesWarns) {
    const auto triggers = nlohmann::json::parse(R"({"triggers": [
        {"id": "the_table", "on": "PropExamined", "map": "M", "x": 2, "y": 2, "prop": 20},
        {"id": "any_prop", "on": "PropExamined", "map": "M", "x": "2", "y": "2"},
        {"id": "elsewhere", "on": "PropExamined", "map": "X", "x": 2, "y": 2},
        {"id": "the_wall", "on": "PropExamined", "x": 1, "y": 1}]})");
    const std::string fix = ": change its x and y in triggers.json";
    // Without its wall the table leaves 2,2 empty: both triggers there lose it.
    EXPECT_EQ(MapEditor::TriggerNote(triggers, scene, MapEditor::Move(scene, f.catalog, {2, 2}, {3, 3}, false)),
              "; the trigger \"the_table\" waits for cell 2,2 to be examined, and nothing is there now" + fix +
                  "; the trigger \"any_prop\" waits for cell 2,2 to be examined, and nothing is there now" + fix);
    // With it, the wall lands on 2,2: examining that still fires a trigger for any prop, not one for the
    // table; and the wall leaves 1,1, which a trigger of every map names.
    EXPECT_EQ(MapEditor::TriggerNote(triggers, scene, MapEditor::Move(scene, f.catalog, {2, 2}, {3, 3}, true)),
              "; the trigger \"the_table\" waits for cell 2,2 to be examined, and prop 20 isn't there now" + fix +
                  "; the trigger \"the_wall\" waits for cell 1,1 to be examined, and nothing is there now" + fix);
    EXPECT_EQ(MapEditor::TriggerNote(triggers, scene, MapEditor::Move(scene, f.catalog, {4, 2}, {1, 0}, true)), "");
    EXPECT_NE(MapEditor::TriggerNote(triggers, scene, MapEditor::Delete(scene, f.catalog, 2, 2, false)), "");
    EXPECT_EQ(MapEditor::TriggerNote(nlohmann::json(), scene, MapEditor::Delete(scene, f.catalog, 2, 2, false)), "");
}
