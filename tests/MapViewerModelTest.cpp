// The map viewer without its window: what it redraws on, what hovering says,
// and the files that keep it to one window.
#include "MapViewerModel.hpp"
#include "GameConfig.hpp"
#include "MapFixture.hpp"

#include <algorithm>
#include <chrono>
#include <functional>
#include <iterator>

namespace fs = std::filesystem;

namespace {

class MapViewerModelTest : public ::testing::Test {
protected:
    void SetUp() override {
        f.images.colors[f.Root() + "/props/Box.png"] = 0xFFC04010;
        f.WritePngs();
        f.Map("E", "0,0,0\n0,0,0\n", "-1,7,-1\n103,300,-1\n");
        f.Map("W", "0,0\n", "-1,999\n");
        folder = fs::u8path(f.Root()) / "mapview";
    }
    MapViewerModel Model(const std::string& map = "E") {
        MapViewerModel m(f.Root(), folder.generic_u8string());
        m.Open(map);
        return m;
    }
    // Makes a file look saved again, without relying on the disk's time resolution.
    void Touch(const std::string& relative) {
        later += std::chrono::seconds(5);
        fs::last_write_time(fs::u8path(f.Root() + "/" + relative), fs::file_time_type::clock::now() + later);
    }
    static std::string Texts(const MapViewerModel& m) {
        std::string all;
        for (const auto& d : m.Problems()) all += d.text + "\n";
        return all;
    }
    Fixture f;
    fs::path folder;
    std::chrono::seconds later{0};
};

}  // namespace

TEST_F(MapViewerModelTest, DependenciesOfAFixtureMap) {
    const std::string r = f.Root();
    std::vector<std::string> expected = {
        r + "/data/display.json",     r + "/data/items.json",    r + "/data/npcs.json",
        r + "/data/props.json",       r + "/data/tiles.json",    r + "/data/bgm_mapping.json", r + "/data/triggers.json", r + "/data/zones.json", r + "/maps/E_ground.csv",
        r + "/data/dialogues.json",   // its warps are ways onto a map
        r + "/maps/E_props.csv",      r + "/maps/connections.txt", r + "/npcs/Chief_Down.png",
        // The Chief's other facings, looked for (an NPC shows another sprite when one appears).
        r + "/npcs/Chief_Left.png",   r + "/npcs/Chief_Right.png", r + "/npcs/Chief_Up.png",
        r + "/props/Box.png",         r + "/props/Card.png",     r + "/tiles/Grass1.png"};
    std::sort(expected.begin(), expected.end());
    EXPECT_EQ(Model().Dependencies(), expected);
}

TEST_F(MapViewerModelTest, NothingChangedMeansNoRedraw) {
    MapViewerModel m = Model();
    EXPECT_GT(m.Picture().w, 0);
    EXPECT_FALSE(m.Poll());
    EXPECT_FALSE(m.Poll());
}

TEST_F(MapViewerModelTest, TouchedJsonMarksChanged) {
    MapViewerModel m = Model();
    Touch("data/props.json");
    EXPECT_TRUE(m.Poll());
    EXPECT_NE(m.statusLine.find("props.json changed"), std::string::npos) << m.statusLine;
    EXPECT_FALSE(m.Poll());
}

TEST_F(MapViewerModelTest, TouchedImageMarksChanged) {
    MapViewerModel m = Model();
    const Rgba before = m.Picture();
    std::string error;
    ASSERT_TRUE(PngIO::SavePng(Rgba::Blank(16, 16, 0xFF0000FF), f.Root() + "/props/Box.png", error)) << error;
    Touch("props/Box.png");
    EXPECT_TRUE(m.Poll());
    EXPECT_NE(m.Picture().px, before.px);   // the new art is shown
    Touch("props/Tower.png");               // not on this map
    EXPECT_FALSE(m.Poll());
}

TEST_F(MapViewerModelTest, MissingImageThatAppearsMarksChanged) {
    f.Map("E", "0,0\n", "105,-1\n");   // NPC 105's "Foo" has no sprite
    MapViewerModel m = Model();
    EXPECT_NE(Texts(m).find("no sprite"), std::string::npos);
    std::string error;
    ASSERT_TRUE(PngIO::SavePng(Rgba::Blank(16, 24, 0xFF0000FF), f.Root() + "/npcs/Foo_Down.png", error)) << error;
    EXPECT_TRUE(m.Poll());
    EXPECT_EQ(Texts(m), "");
}

TEST_F(MapViewerModelTest, EditedMapIsRedrawn) {
    MapViewerModel m = Model();
    f.Map("E", "0,0,0,0\n0,0,0,0\n", "-1,7,-1,-1\n103,300,-1,-1\n");
    Touch("maps/E_props.csv");
    EXPECT_TRUE(m.Poll());
    EXPECT_EQ(m.CurrentScene().w, 4);
}

TEST_F(MapViewerModelTest, ParseErrorKeepsLastGoodPicture) {
    MapViewerModel m = Model();
    const Rgba good = m.Picture();
    f.Map("E", "0,0,0\n0,0,0\n", "-1,5a,-1\n");   // half-written: a bad cell and a missing row
    Touch("maps/E_props.csv");
    EXPECT_TRUE(m.Poll());
    EXPECT_EQ(m.Picture().px, good.px);
    EXPECT_NE(Texts(m).find("not a number: \"5a\""), std::string::npos) << Texts(m);
    EXPECT_NE(m.statusLine.find("last good"), std::string::npos) << m.statusLine;

    f.Map("E", "0,0,0\n0,0,0\n", "-1,-1,-1\n103,300,-1\n");
    Touch("maps/E_props.csv");
    EXPECT_TRUE(m.Poll());
    EXPECT_NE(m.Picture().px, good.px);   // the box is gone
    EXPECT_EQ(Texts(m), "");
}

TEST_F(MapViewerModelTest, HalfWrittenJsonKeepsLastGoodPicture) {
    MapViewerModel m = Model();
    const Rgba good = m.Picture();
    f.Data("props.json", R"({"props": [{"id": 7,)");
    Touch("data/props.json");
    EXPECT_TRUE(m.Poll());
    EXPECT_EQ(m.Picture().px, good.px);
    EXPECT_FALSE(m.Problems().empty());
}

TEST_F(MapViewerModelTest, OpeningABrokenMapStillDrawsIt) {
    f.Map("B", "0,0\n", "5a,7\n");
    MapViewerModel m = Model();
    const Rgba other = m.Picture();
    m.Open("B");
    EXPECT_EQ(m.CurrentScene().map, "B");   // never the previous map's picture
    EXPECT_NE(m.Picture().px, other.px);
    EXPECT_NE(Texts(m).find("not a number"), std::string::npos);
}

TEST_F(MapViewerModelTest, HoverTextForPropNpcItemEmptyAndOutside) {
    const MapViewerModel m = Model();
    EXPECT_EQ(m.HoverText(1, 0), "x 1, y 0 | ground 0 Grass1.png | prop 7 BOX, 1x1 cells, solid");
    EXPECT_EQ(m.HoverText(0, 1), "x 0, y 1 | ground 0 Grass1.png | NPC 103 Chief, blocks the player only when its visibleIf holds");
    EXPECT_EQ(m.HoverText(1, 1), "x 1, y 1 | ground 0 Grass1.png | item 300 Card");
    EXPECT_EQ(m.HoverText(2, 1), "x 2, y 1 | ground 0 Grass1.png");
    EXPECT_EQ(m.HoverText(3, 0), "");
    EXPECT_EQ(m.HoverText(-1, 0), "");
    f.Map("U", "0,44\n", "999,5620\n");
    const MapViewerModel u = Model("U");
    EXPECT_EQ(u.HoverText(0, 0), "x 0, y 0 | ground 0 Grass1.png | prop 999 WALL, invisible, solid");
    EXPECT_EQ(u.HoverText(1, 0), "x 1, y 0 | ground 44 unknown id | 5620 unknown id\n"   // and the cell's problems, as marked
                                 "error: unknown id 44 at U (x 1, y 0) = line 1, field 2\n"
                                 "error: unknown id 5620 at U (x 1, y 0) = line 1, field 2");
    f.Data("tiles.json", R"({"tiles": [{"id": 0, "texture": "Grass1.png"}, {"id": 1, "texture": "Grass1.png", "walkable": false},
                                       {"id": 3, "texture": "Pond.png", "walkable": false}]})");
    f.Map("U", "3,-1\n", "-1,-1\n");
    const MapViewerModel g = Model("U");
    EXPECT_EQ(g.HoverText(0, 0), "x 0, y 0 | ground 3 Pond.png, not walkable");
    EXPECT_EQ(g.HoverText(1, 0), "x 1, y 0 | no ground tile, not walkable");
}

TEST_F(MapViewerModelTest, CellAtPixelIsTheInverseOfCellToPixel) {
    const MapViewerModel m = Model();
    for (int y = 0; y < 2; ++y)
        for (int x = 0; x < 3; ++x) {
            const auto p = MapPreview::CellToPixel(m.CurrentScene(), m.options, x, y);
            EXPECT_EQ(m.CellAtPixel(p.x + 1.0f, p.y + 1.0f), glm::ivec2(x, y));
            EXPECT_EQ(m.CellAtPixel(p.x + 14.0f, p.y + 14.0f), glm::ivec2(x, y));
        }
    const auto p = MapPreview::CellToPixel(m.CurrentScene(), m.options, 0, 0);
    EXPECT_EQ(m.CellAtPixel(p.x - 1.0f, p.y + 1.0f).x, -1);   // the gutter isn't cell 0
}

TEST_F(MapViewerModelTest, OptionsReachRender) {
    MapViewerModel m = Model("W");
    auto reds = [&] { return std::count(m.Picture().px.begin(), m.Picture().px.end(), 0xFFFF0000u); };
    m.options.legend = false;
    m.Redraw();
    EXPECT_GT(reds(), 0);
    m.options.walls = false;
    m.Redraw();
    EXPECT_EQ(reds(), 0);
}

TEST_F(MapViewerModelTest, ProblemsKnowTheirCell) {
    const MapViewerModel m = Model("T");
    const auto it = std::find_if(m.Problems().begin(), m.Problems().end(),
                                 [](const Diagnostic& d) { return d.text.rfind("unknown id 5620", 0) == 0; });
    ASSERT_NE(it, m.Problems().end());
    EXPECT_EQ(it->x, 1);   // clicking it in the viewer goes there
    EXPECT_EQ(it->y, 1);
    EXPECT_NE(m.HoverText(1, 1).find("\nerror: unknown id 5620"), std::string::npos) << m.HoverText(1, 1);   // and the mark there says it
    EXPECT_EQ(m.HoverText(0, 1).find("error:"), std::string::npos);
}

TEST_F(MapViewerModelTest, StaleLockIsIgnored) {
    fs::create_directories(folder);
    std::ofstream(folder / "viewer.lock") << 999999;
    MapViewerModel m(f.Root(), folder.generic_u8string());
    EXPECT_TRUE(m.ClaimLock(42, "RPGEngine", [](int, const std::string&) { return false; }));
    std::ifstream in(folder / "viewer.lock");
    int pid = 0;
    in >> pid;
    EXPECT_EQ(pid, 42);
}

TEST_F(MapViewerModelTest, LiveLockRefuses) {
    MapViewerModel first(f.Root(), folder.generic_u8string()), second(f.Root(), folder.generic_u8string());
    auto alive = [](int pid, const std::string&) { return pid == 42; };
    EXPECT_TRUE(first.ClaimLock(42, "RPGEngine", alive));
    EXPECT_FALSE(second.ClaimLock(43, "RPGEngine", alive));
    second.ReleaseLock();   // not its lock
    EXPECT_TRUE(fs::exists(folder / "viewer.lock"));
    first.ReleaseLock();
    EXPECT_TRUE(second.ClaimLock(43, "RPGEngine", alive));
}

TEST_F(MapViewerModelTest, GarbageInTheLockIsIgnored) {
    fs::create_directories(folder);
    std::ofstream(folder / "viewer.lock") << "not a pid";
    MapViewerModel m(f.Root(), folder.generic_u8string());
    EXPECT_TRUE(m.ClaimLock(42, "RPGEngine", [](int, const std::string&) { return true; }));
}

TEST_F(MapViewerModelTest, RequestIsConsumedOnce) {
    MapViewerModel open = Model();
    EXPECT_EQ(open.TakeRequest(), std::nullopt);
    MapViewerModel(f.Root(), folder.generic_u8string()).WriteRequest("W");
    EXPECT_TRUE(open.RequestPending());
    EXPECT_EQ(open.TakeRequest(), "W");
    EXPECT_FALSE(open.RequestPending());
    EXPECT_EQ(open.TakeRequest(), std::nullopt);
    // No map named: the window is asked for, on whatever map it shows.
    MapViewerModel(f.Root(), folder.generic_u8string()).WriteRequest("");
    EXPECT_EQ(open.TakeRequest(), "");
    EXPECT_FALSE(open.RequestPending());
    EXPECT_EQ(open.TakeRequest(), std::nullopt);
}

TEST_F(MapViewerModelTest, OnlyOurProgramsCountAsAnOpenViewer) {
    const int self = MapViewerModel::CurrentProcessId();
    EXPECT_TRUE(MapViewerModel::ViewerProcessAlive(self, MapViewerModel::CurrentProcessName()));
    EXPECT_TRUE(MapViewerModel::ViewerProcessAlive(self, ""));   // an old lock: RPGEngineTests starts with RPGEngine
    for (int pid : {0, -1, 999999999}) EXPECT_FALSE(MapViewerModel::ViewerProcessAlive(pid, "RPGEngine")) << pid;
}

TEST_F(MapViewerModelTest, AViewerOfAnyOfOurGamesHoldsTheLock) {
    // Lost Property's viewer is called LostProperty, not RPGEngine-something.
    const std::string self = MapViewerModel::CurrentProcessName();
    EXPECT_NE(self.find("RPGEngineTests"), std::string::npos) << self;
    EXPECT_FALSE(MapViewerModel::ViewerProcessAlive(MapViewerModel::CurrentProcessId(), "LostProperty"));

    auto alive = [](int pid, const std::string& name) { return pid == 42 && name == "LostProperty"; };
    MapViewerModel first(f.Root(), folder.generic_u8string()), second(f.Root(), folder.generic_u8string());
    EXPECT_TRUE(first.ClaimLock(42, "LostProperty", alive));
    EXPECT_FALSE(second.ClaimLock(43, "LostProperty", alive));
    second.WriteRequest("W");
    EXPECT_EQ(first.TakeRequest(), "W");

    // Another game's folder has a viewer of its own; the requests and the lock stay apart.
    const std::string otherRoot = f.Root() + "/../another_game/Resources";   // never read
    MapViewerModel elsewhere(otherRoot, folder.generic_u8string());
    EXPECT_TRUE(elsewhere.ClaimLock(44, "RPGEngine", alive));
    elsewhere.WriteRequest("X");
    EXPECT_EQ(first.TakeRequest(), std::nullopt);
    EXPECT_EQ(elsewhere.TakeRequest(), "X");
    first.ReleaseLock();   // the lock is the other viewer's by now
    EXPECT_TRUE(fs::exists(folder / "viewer.lock"));
    elsewhere.ReleaseLock();
    EXPECT_FALSE(fs::exists(folder / "viewer.lock"));
}

TEST_F(MapViewerModelTest, AMapMadeWhileTheViewerIsOpenCanBeOpened) {
    MapViewerModel m = Model();
    f.Map("GENERATED_X", "0\n", "-1\n");
    f.Map("Office", "0,0\n", "-1,7\n");
    EXPECT_EQ(m.Maps(), (std::vector<std::string>{"E", "Office", "T", "W", "X"}));
    EXPECT_TRUE(m.Open("Office"));
    EXPECT_EQ(m.CurrentScene().map, "Office");
}

TEST_F(MapViewerModelTest, OpeningAMapThatIsntThereKeepsTheCurrentOne) {
    MapViewerModel m = Model();
    EXPECT_FALSE(m.Open("Nowhere"));
    EXPECT_EQ(m.CurrentScene().map, "E");
    EXPECT_GT(m.Picture().w, 0);
    EXPECT_EQ(m.statusLine, "there is no map \"Nowhere\"");
}

TEST_F(MapViewerModelTest, TheMapAtTheOtherEndOfAWarpIsADependency) {
    f.Map("D", "0,0\n", "-1,990\n");
    f.Connections("D 0 0 -> N 0 0\n");
    MapViewerModel m = Model("D");
    EXPECT_NE(Texts(m).find("there is no map \"N\""), std::string::npos) << Texts(m);
    f.Map("N", "0,0\n", "-1,990\n");   // made while the viewer is open
    EXPECT_TRUE(m.Poll());
    EXPECT_EQ(Texts(m).find("there is no map"), std::string::npos) << Texts(m);
    f.Map("N", "0,0\n", "999,990\n");
    Touch("maps/N_props.csv");
    EXPECT_TRUE(m.Poll());
    EXPECT_NE(Texts(m).find("lands on a cell that is not walkable"), std::string::npos) << Texts(m);
}

// A 3x2-cell table whose top-left cell is transparent, placed at 2,2 and drawn half a cell up.
class FootprintTest : public MapViewerModelTest {
protected:
    void SetUp() override {
        MapViewerModelTest::SetUp();
        f.Data("props.json", R"({"props": [
            {"id": 9, "textures": ["Table.png"], "offsetY": 24.0, "walkable": false},
            {"id": 990, "comment": "DOOR", "walkable": false},
            {"id": 999, "comment": "WALL", "walkable": false}]})");
        Rgba table = Rgba::Blank(48, 32, 0xFF604020);
        Raster::Fill(table, 0, 0, 48, 32, 0xFF604020);
        for (int y = 0; y < 16; ++y)
            for (int x = 0; x < 16; ++x) table.px[y * 48 + x] = 0;
        std::string error;
        EXPECT_TRUE(PngIO::SavePng(table, f.Root() + "/props/Table.png", error)) << error;
        f.Map("F", "0,0,0,0,0\n0,0,0,0,0\n0,0,0,0,0\n0,0,0,0,0\n",
              "-1,-1,-1,-1,-1\n-1,-1,-1,-1,-1\n-1,999,9,-1,-1\n-1,-1,-1,-1,-1\n");
    }
    using Cells = std::vector<glm::ivec2>;
};

TEST_F(FootprintTest, EveryCoveredCellNamesTheProp) {
    const MapViewerModel m = Model("F");
    const std::string cells = "\n9 covers 5 cells, 3 of them walkable: y 1: x 2-3; y 2: x 3";
    EXPECT_EQ(m.HoverText(2, 2), "x 2, y 2 | ground 0 Grass1.png | prop 9 Table.png, 3x2 cells, solid" + cells);
    EXPECT_EQ(m.HoverText(3, 1), "x 3, y 1 | ground 0 Grass1.png\npart of 9 Table.png placed at 2,2; this cell is walkable" + cells);
    EXPECT_EQ(m.HoverText(1, 2), "x 1, y 2 | ground 0 Grass1.png | prop 999 WALL, invisible, solid\n"
                                 "part of 9 Table.png placed at 2,2" + cells);
    // Inside the image, but nothing is drawn there: no "part of" (only the cell's own warning, as marked).
    EXPECT_EQ(m.HoverText(1, 1), "x 1, y 1 | ground 0 Grass1.png\nwarning: draw order of tile 0 (x 1, y 1) and prop 9 (x 2, y 2) "
                                 "depends on where the camera is; the image shows the order seen from prop 9");
}

TEST_F(FootprintTest, TheWholeFootprintIsOutlinedFromAnyCell) {
    const MapViewerModel m = Model("F");
    for (const auto& c : Cells{{2, 2}, {3, 1}, {1, 2}}) {
        const Footprint p = m.FootprintAt(c.x, c.y);
        EXPECT_EQ(p.id, 9);
        EXPECT_EQ(p.placed, glm::ivec2(2, 2));
        EXPECT_EQ(p.cells, (Cells{{2, 1}, {3, 1}, {1, 2}, {2, 2}, {3, 2}}));
        EXPECT_EQ(p.walkable, (Cells{{2, 1}, {3, 1}, {3, 2}}));
    }
    EXPECT_EQ(m.FootprintAt(1, 1).id, 0);
    EXPECT_EQ(m.FootprintAt(0, 0).id, 0);
    EXPECT_EQ(m.FootprintAt(-1, 9).id, 0);
}

TEST_F(FootprintTest, ARimOfOnePixelIsNotCovering) {
    std::string error;
    ASSERT_TRUE(PngIO::SavePng(Rgba::Blank(18, 48, 0xFF604020), f.Root() + "/props/Table.png", error)) << error;
    const MapViewerModel m = Model("F");   // one pixel over on either side, half a cell up
    EXPECT_EQ(m.FootprintAt(2, 2).cells, (Cells{{2, 0}, {2, 1}, {2, 2}, {2, 3}}));
}

TEST_F(FootprintTest, WallsChangeWhatIsWalkable) {
    MapViewerModel m = Model("F");
    f.Map("F", "0,0,0,0,0\n0,0,0,0,0\n0,0,0,0,0\n0,0,0,0,0\n",
          "-1,-1,-1,-1,-1\n-1,-1,999,999,-1\n-1,999,9,999,-1\n-1,-1,-1,-1,-1\n");
    Touch("maps/F_props.csv");
    EXPECT_TRUE(m.Poll());
    EXPECT_NE(m.HoverText(2, 2).find("\n9 covers 5 cells, none of them walkable"), std::string::npos)
        << m.HoverText(2, 2);
}

TEST_F(FootprintTest, AnNpcThatAlwaysStandsThereBlocksItsCell) {
    f.Data("npcs.json", R"({"npcs": [
        {"id": 103, "texture": "Chief", "visibleIf": [{"flag": "x"}]}, {"id": 106, "texture": "Chief"},
        {"id": 107, "texture": "Chief", "movement": {"type": "WANDER"}}]})");
    f.Map("F", "0,0,0,0,0\n0,0,0,0,0\n0,0,0,0,0\n0,0,0,0,0\n",
          "-1,-1,-1,-1,-1\n-1,-1,106,103,-1\n-1,999,9,107,-1\n-1,-1,-1,-1,-1\n");
    const MapViewerModel m = Model("F");
    EXPECT_EQ(m.FootprintAt(2, 2).walkable, (Cells{{3, 1}, {3, 2}}));
    EXPECT_NE(m.HoverText(2, 1).find("NPC 106 Chief, blocks the player"), std::string::npos) << m.HoverText(2, 1);
    EXPECT_NE(m.HoverText(3, 2).find("NPC 107 Chief, walks around, blocks the player"), std::string::npos) << m.HoverText(3, 2);
    EXPECT_EQ(m.FootprintAt(2, 1).id, 9);   // the table, not the NPC on it
}

TEST_F(MapViewerModelTest, HoverMentionsWarpsAndLandings) {
    const MapViewerModel m = Model("T");
    EXPECT_EQ(m.HoverText(2, 0), "x 2, y 0 | ground 0 Grass1.png\na warp to X 1,1 starts here");
    EXPECT_EQ(m.HoverText(2, 1), "x 2, y 1 | ground 0 Grass1.png\nthe warp from X 0,0 lands here");
    EXPECT_EQ(m.HoverText(0, 0), "x 0, y 0 | ground 0 Grass1.png\na warp to X 1,1 starts here (broken: see Problems)\n"
                                 "error: T 0 0 -> X 1 1: T 0 0 has no door (990) next to it, so the warp can never trigger");
    EXPECT_EQ(m.HoverText(3, 0), "x 3, y 0 | ground 0 Grass1.png | prop 990 DOOR, invisible, solid\n"
                                 "the door of the warp at 2,0 to X 1,1");
}

TEST_F(MapViewerModelTest, HoverSaysWhatTheScreenShows) {
    std::string row, rows;
    for (int x = 0; x < 40; ++x) row += x ? ",-1" : "-1";
    for (int y = 0; y < 30; ++y) rows += row + "\n";
    f.Map("Big", rows, rows);
    MapViewerModel m = Model("Big");
    EXPECT_EQ(m.HoverText(20, 15).find("screen"), std::string::npos);
    m.showCamera = true;
    EXPECT_EQ(m.HoverText(20, 15), "x 20, y 15 | no ground tile, not walkable\n"
                                   "with the player here, the screen shows x 11-29, y 10-20");
    EXPECT_NE(m.HoverText(2, 29).find("shows x 0-11, y 24-29"), std::string::npos);   // no cells outside the map
}

// ---- Editing ----

namespace {
std::string Bytes(const std::string& path) {
    std::string bytes;
    EXPECT_TRUE(SafeFile::Read(path, bytes)) << path;
    return bytes;
}
}  // namespace

TEST_F(MapViewerModelTest, AnEditIsInTheFileAndThePicture) {
    MapViewerModel m = Model();
    const std::string before = Bytes(f.PropsCsv("E"));
    const Rgba picture = m.Picture();
    EXPECT_EQ(m.WhyNotEditable(), "");
    EXPECT_TRUE(m.Do({{{2, 1, 7}}, "placed it"}));
    EXPECT_EQ(Bytes(f.PropsCsv("E")), "-1,7,-1\n103,300, 7\n");
    EXPECT_EQ(m.CurrentScene().props[1][2], 7);
    EXPECT_NE(m.Picture().px, picture.px);
    EXPECT_NE(m.statusLine.find("placed it"), std::string::npos) << m.statusLine;
    EXPECT_FALSE(m.Poll());   // our own write is not news

    EXPECT_TRUE(m.CanUndo());
    EXPECT_TRUE(m.Undo());
    EXPECT_NE(m.statusLine.find("placed it"), std::string::npos) << m.statusLine;
    EXPECT_EQ(Bytes(f.PropsCsv("E")), before);
    EXPECT_EQ(m.Picture().px, picture.px);
    EXPECT_TRUE(m.Redo());
    EXPECT_EQ(m.CurrentScene().props[1][2], 7);
    EXPECT_TRUE(m.UndoAll());
    EXPECT_EQ(Bytes(f.PropsCsv("E")), before);
    EXPECT_FALSE(m.CanUndo());
}

TEST_F(MapViewerModelTest, ARefusalOnlyShowsItsMessage) {
    MapViewerModel m = Model();
    EXPECT_FALSE(m.Do({{}, "8,0 holds a table"}));
    EXPECT_EQ(m.statusLine, "8,0 holds a table");
    EXPECT_FALSE(m.CanUndo());
    EXPECT_FALSE(fs::exists(folder / "backup"));
}

TEST_F(MapViewerModelTest, TheFirstEditKeepsACopyOfTheFile) {
    MapViewerModel m = Model();
    const std::string before = Bytes(f.PropsCsv("E"));
    m.Do({{{2, 1, 7}}, "a"});
    EXPECT_NE(m.statusLine.find("backup"), std::string::npos) << m.statusLine;
    m.Do({{{2, 0, 7}}, "b"});
    std::vector<fs::path> copies;
    for (const auto& e : fs::directory_iterator(folder / "backup")) copies.push_back(e.path());
    ASSERT_EQ(copies.size(), 1u);
    EXPECT_EQ(copies[0].filename().u8string().rfind("E_props_", 0), 0u);
    EXPECT_EQ(Bytes(copies[0].u8string()), before);
}

TEST_F(MapViewerModelTest, NoCopyNoEdit) {
    MapViewerModel m = Model();
    fs::create_directories(folder);
    std::ofstream(folder / "backup") << "in the way";
    const std::string before = Bytes(f.PropsCsv("E"));
    EXPECT_FALSE(m.Do({{{2, 1, 7}}, "a"}));
    EXPECT_NE(m.statusLine.find("copy"), std::string::npos) << m.statusLine;
    EXPECT_EQ(Bytes(f.PropsCsv("E")), before);
}

TEST_F(MapViewerModelTest, NoEditingOnAnOldPicture) {
    MapViewerModel m = Model();
    const std::string good = Bytes(f.Root() + "/data/props.json"), before = Bytes(f.PropsCsv("E"));
    f.Data("props.json", good.substr(0, good.size() / 2));
    Touch("data/props.json");
    m.Poll();
    EXPECT_NE(m.WhyNotEditable().find("props.json"), std::string::npos) << m.WhyNotEditable();
    EXPECT_FALSE(m.Do({{{2, 1, 7}}, "a"}));
    EXPECT_NE(m.statusLine.find("props.json"), std::string::npos) << m.statusLine;
    EXPECT_EQ(Bytes(f.PropsCsv("E")), before);
    f.Data("props.json", good);
    Touch("data/props.json");
    m.Poll();
    EXPECT_EQ(m.WhyNotEditable(), "");
    EXPECT_TRUE(m.Do({{{2, 1, 7}}, "a"}));
}

TEST_F(MapViewerModelTest, NoEditingOfABrokenLayer) {
    f.Map("E", "0,0,0\n0,0,0\n", "-1,5a,-1\n-1,-1,-1\n");
    MapViewerModel m = Model();   // drawn, as there is no older picture
    EXPECT_NE(m.WhyNotEditable().find("E_props.csv"), std::string::npos) << m.WhyNotEditable();
    EXPECT_FALSE(m.Do({{{2, 1, 7}}, "a"}));
}

TEST_F(MapViewerModelTest, WhatIsWalledOffCanBeRepairedInTheEditor) {
    f.Map("R", "0,0,0,0\n0,0,0,0\n", "-1,-1,999,-1\n990,-1,999,-1\n");
    f.Connections("X 0 0 -> R 0 0\nR 0 0 -> X 1 1\n");
    f.Data("zones.json", R"({"zones": [{"id": "corner", "map": "R", "x": 3, "y": 0}]})");
    f.Data("triggers.json", R"({"triggers": [{"id": "look", "on": "ZoneEntered", "zone": "corner", "then": []}]})");
    MapViewerModel m = Model("R");
    auto walledOff = [&] { return !m.Problems().empty() && m.Problems()[0].error && Texts(m).find("\"corner\"") != std::string::npos; };
    ASSERT_TRUE(walledOff()) << Texts(m);
    // The map is shown as it is, and editing stays on.
    EXPECT_EQ(m.WhyNotEditable(), "");
    EXPECT_EQ(m.statusLine, "opened R");
    EXPECT_NE(m.HoverText(3, 0).find("error: zone \"corner\""), std::string::npos) << m.HoverText(3, 0);
    ASSERT_TRUE(m.Do({{{2, 0, -1}}, "took a wall away"}));
    EXPECT_EQ(m.CurrentScene().props[0][2], -1);
    EXPECT_FALSE(walledOff());
    // The wall is back, and a conversation leads behind it instead.
    ASSERT_TRUE(m.Undo());
    EXPECT_TRUE(walledOff());
    EXPECT_EQ(m.CurrentScene().props[0][2], 999);
    EXPECT_EQ(m.WhyNotEditable(), "");
    f.Data("dialogues.json", R"({"dialogues": [{"id": "guide", "nodes": {"start": {"then": [{"warp": "R 3 0"}]}}}]})");
    EXPECT_TRUE(m.Poll());
    EXPECT_FALSE(walledOff());
}

// A wall before a door is an error on the map, and can be taken away there.
TEST_F(MapViewerModelTest, AWallBeforeADoorCanBeRepairedInTheEditor) {
    const StartPosition start = MakeGame()->Start();   // the walk begins there: a wall right of it, then the door
    std::string ground, props;
    for (int y = 0; y <= start.y; ++y) {
        for (int x = 0; x < start.x; ++x) { ground += "0,"; props += "-1,"; }
        ground += "0,0,0,0\n";
        props += y == start.y ? "-1,999,-1,990\n" : "-1,999,-1,-1\n";
    }
    f.Map(start.map, ground, props);
    f.Connections(start.map + " " + std::to_string(start.x + 2) + " " + std::to_string(start.y) + " -> X 1 1\n");
    MapViewerModel m = Model(start.map);
    ASSERT_NE(Texts(m).find("nothing else leads to X 1 1"), std::string::npos) << Texts(m);
    EXPECT_TRUE(m.Problems()[0].error);
    EXPECT_NE(m.HoverText(start.x + 2, start.y).find("the player can't walk to"), std::string::npos);
    EXPECT_EQ(m.WhyNotEditable(), "");
    ASSERT_TRUE(m.Do({{{start.x + 1, start.y, -1}}, "took a wall away"}));
    EXPECT_EQ(Texts(m).find("the player can't walk to"), std::string::npos) << Texts(m);
}

TEST_F(MapViewerModelTest, AnotherMapsChangeCanSettleWhatIsWalledOff) {
    // The card lies on both maps, which no warp joins: walled off here, and on S until its wall goes.
    f.Map("R", "0,0,0\n", "990,999,300\n");
    f.Map("S", "0,0,0\n", "990,999,300\n");
    f.Connections("X 0 0 -> R 0 0\nX 0 0 -> S 0 0\n");
    MapViewerModel m = Model("R");
    auto card = [&] {
        for (const auto& d : m.Problems())
            if (d.text.rfind("item 300", 0) == 0) return d.error ? "error" : "warning";
        return "";
    };
    EXPECT_STREQ(card(), "error");
    f.Map("S", "0,0,0\n", "990,-1,300\n");
    fs::last_write_time(fs::u8path(f.Root() + "/maps/S_props.csv"), fs::file_time_type::clock::now() + std::chrono::hours(1));
    EXPECT_TRUE(m.Poll());
    EXPECT_STREQ(card(), "warning");
    f.Map("S", "0,0,0\n", "990,999,300\n");   // and back, from the warning
    fs::last_write_time(fs::u8path(f.Root() + "/maps/S_props.csv"), fs::file_time_type::clock::now() + std::chrono::hours(2));
    EXPECT_TRUE(m.Poll());
    EXPECT_STREQ(card(), "error");
}

TEST_F(MapViewerModelTest, AnOutsideChangeBeforeTheEditWins) {
    MapViewerModel m = Model();
    m.Do({{{2, 1, 7}}, "a"});
    f.Map("E", "0,0,0\n0,0,0\n", "-1,7,999\n103,300,-1\n");   // saved in VS Code, not noticed yet
    EXPECT_FALSE(m.Do({{{0, 0, 7}}, "b"}));
    EXPECT_NE(m.statusLine.find("not applied"), std::string::npos) << m.statusLine;
    EXPECT_EQ(Bytes(f.PropsCsv("E")), "-1,7,999\n103,300,-1\n");
    EXPECT_EQ(m.CurrentScene().props[0][2], 999);   // and it is shown
    EXPECT_FALSE(m.CanUndo());
    EXPECT_TRUE(m.Do({{{0, 0, 7}}, "b"}));
}

TEST_F(MapViewerModelTest, UndoOutlivesOtherMapsAndOtherFiles) {
    MapViewerModel m = Model();
    const std::string before = Bytes(f.PropsCsv("E"));
    m.Do({{{2, 1, 7}}, "a"});
    Touch("data/npcs.json");
    m.Poll();
    EXPECT_TRUE(m.CanUndo());
    m.Open("W");
    EXPECT_FALSE(m.CanUndo());
    m.Open("E");
    EXPECT_TRUE(m.Undo());
    EXPECT_EQ(Bytes(f.PropsCsv("E")), before);

    m.Do({{{2, 1, 7}}, "a"});
    f.Map("E", "0,0,0\n0,0,0\n", "-1,-1,-1\n103,300,-1\n");
    Touch("maps/E_props.csv");
    m.Poll();
    EXPECT_FALSE(m.CanUndo());
    EXPECT_NE(m.statusLine.find("undo"), std::string::npos) << m.statusLine;
}

TEST_F(MapViewerModelTest, PlacesOfFindsAnIdInEveryMap) {
    f.Map("N", "0,0\n0,0\n", "-1,103\n103,-1\n");
    MapViewerModel m = Model();
    EXPECT_EQ(m.PlacesOf(103, {0, 1}), (std::vector<std::string>{"N 1,0", "N 0,1", "T 0,2"}));   // T: the fixture's own map
    EXPECT_EQ(m.PlacesOf(103, {-1, -1}), (std::vector<std::string>{"E 0,1", "N 1,0", "N 0,1", "T 0,2"}));
    EXPECT_TRUE(m.PlacesOf(42, {-1, -1}).empty());
}

TEST_F(MapViewerModelTest, AMoveIsOneStepAndPlacesOfSeesIt) {
    MapViewerModel m = Model();
    ASSERT_TRUE(m.Do(MapEditor::Move(m.CurrentScene(), m.Catalog(), {0, 1}, {2, 1}, true)));
    EXPECT_EQ(m.CurrentScene().props, (MapLayer{{-1, 7, -1}, {-1, 300, 103}}));
    EXPECT_EQ(m.PlacesOf(103, {-1, -1}), (std::vector<std::string>{"E 2,1", "T 0,2"}));
    ASSERT_TRUE(m.Undo());
    EXPECT_EQ(m.CurrentScene().props, (MapLayer{{-1, 7, -1}, {103, 300, -1}}));
    EXPECT_FALSE(m.CanUndo());
}

TEST_F(MapViewerModelTest, MovingManyIsOneStep) {
    MapViewerModel m = Model();
    const auto cells = MapEditor::InRect(m.CurrentScene(), {0, 1}, {1, 1});   // 103 and 300
    ASSERT_TRUE(m.Do(MapEditor::MoveMany(m.CurrentScene(), m.Catalog(), cells, {1, 0}, true)));
    EXPECT_EQ(m.CurrentScene().props, (MapLayer{{-1, 7, -1}, {-1, 103, 300}}));
    ASSERT_TRUE(m.Undo());
    EXPECT_EQ(m.CurrentScene().props, (MapLayer{{-1, 7, -1}, {103, 300, -1}}));
    EXPECT_FALSE(m.CanUndo());
}

TEST_F(MapViewerModelTest, APasteUndoneLeavesTheFileAsItWas) {
    const auto text = [&] {
        std::ifstream in(fs::u8path(f.Root() + "/maps/E_props.csv"), std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(in), {});
    };
    const std::string before = text();
    MapViewerModel m = Model();
    const MapEditor::Clip clip = MapEditor::Copy(m.CurrentScene(), {{1, 1}}, true);   // the card
    ASSERT_TRUE(m.Do(MapEditor::Stamp(m.CurrentScene(), m.Catalog(), clip, {2, 1})));
    EXPECT_EQ(m.CurrentScene().props, (MapLayer{{-1, 7, -1}, {103, 300, 300}}));
    EXPECT_NE(text(), before);
    ASSERT_TRUE(m.Undo());
    EXPECT_EQ(text(), before);
}

TEST_F(MapViewerModelTest, AnNpcInHandIsDrawnAsItsSprite) {
    MapViewerModel m = Model();
    const Rgba art = m.Art(*m.Catalog().Find(103, false));   // npcs/Chief, drawn as Chief_Down.png
    EXPECT_EQ(art.w, 16);
    EXPECT_EQ(art.h, 24);
    EXPECT_EQ(m.Art(*m.Catalog().Find(104, false)).w, 0);    // "visible": false: the game draws nothing
}

TEST_F(MapViewerModelTest, APropInHandShowsWhatItWouldCover) {
    MapViewerModel m = Model();
    const Footprint tower = m.IfPlaced(8, 0, 1);   // not on this map yet
    EXPECT_EQ(tower.id, 8);
    EXPECT_EQ(tower.cells, (std::vector<glm::ivec2>{{0, 0}, {0, 1}}));   // the part on the map
    EXPECT_EQ(m.IfPlaced(999, 2, 0).cells, (std::vector<glm::ivec2>{{2, 0}}));
    EXPECT_EQ(m.IfPlaced(8, 9, 9).id, 0);   // outside
}

TEST_F(MapViewerModelTest, GroundEditsGoToTheGroundLayer) {
    MapViewerModel m = Model();
    const std::string ground = f.Root() + "/maps/E_ground.csv", props = Bytes(f.PropsCsv("E"));
    EXPECT_TRUE(m.Do({{{2, 1, -1}}, "dug a hole", true}));
    EXPECT_EQ(Bytes(ground), "0,0,0\n0,0,-1\n");
    EXPECT_EQ(Bytes(f.PropsCsv("E")), props);
    EXPECT_EQ(m.CurrentScene().ground[1][2], -1);
    EXPECT_NE(m.statusLine.find("backup/E_ground_"), std::string::npos) << m.statusLine;
    EXPECT_FALSE(m.Poll());
}

TEST_F(MapViewerModelTest, UndoGoesBackThroughBothLayersInOrder) {
    MapViewerModel m = Model();
    const std::string ground = f.Root() + "/maps/E_ground.csv";
    const std::string g0 = Bytes(ground), p0 = Bytes(f.PropsCsv("E"));
    m.Do({{{2, 1, 7}}, "prop"});
    m.Do({{{0, 0, -1}}, "tile", true});
    m.Do({{{2, 0, 7}}, "prop 2"});
    m.Undo();
    EXPECT_NE(m.statusLine.find("prop 2"), std::string::npos) << m.statusLine;
    m.Undo();
    EXPECT_NE(m.statusLine.find("tile"), std::string::npos) << m.statusLine;
    EXPECT_EQ(Bytes(ground), g0);
    EXPECT_EQ(m.CurrentScene().props[1][2], 7);
    m.Redo();
    EXPECT_NE(m.statusLine.find("tile"), std::string::npos) << m.statusLine;
    EXPECT_TRUE(m.CanRedo());
    m.Do({{{1, 0, -1}}, "tile 2", true});   // ends redo, also of the other layer
    EXPECT_FALSE(m.CanRedo());
    EXPECT_TRUE(m.UndoAll());
    EXPECT_EQ(Bytes(ground), g0);
    EXPECT_EQ(Bytes(f.PropsCsv("E")), p0);
    EXPECT_FALSE(m.CanUndo());
    for (int i = 0; i < 3; ++i) EXPECT_TRUE(m.Redo()) << i;
    EXPECT_FALSE(m.CanRedo());
    EXPECT_EQ(m.CurrentScene().ground[0], (std::vector<int>{-1, -1, 0}));
}

TEST_F(MapViewerModelTest, AnOutsideChangeToOneLayerKeepsTheOthersUndo) {
    MapViewerModel m = Model();
    const std::string p0 = Bytes(f.PropsCsv("E"));
    m.Do({{{0, 0, -1}}, "tile", true});
    m.Do({{{2, 1, 7}}, "prop"});
    m.Do({{{1, 0, -1}}, "tile 2", true});
    std::ofstream(f.Root() + "/maps/E_ground.csv", std::ios::binary) << "0,0,0\n0,-1,0\n";
    EXPECT_FALSE(m.UndoAll());   // it stops at the ground layer
    EXPECT_NE(m.statusLine.find("E_ground.csv was changed outside"), std::string::npos) << m.statusLine;
    EXPECT_EQ(Bytes(f.Root() + "/maps/E_ground.csv"), "0,0,0\n0,-1,0\n");
    while (m.CanUndo()) ASSERT_TRUE(m.Undo());
    EXPECT_EQ(Bytes(f.PropsCsv("E")), p0);
    EXPECT_TRUE(m.Redo());
    EXPECT_EQ(m.CurrentScene().props[1][2], 7);
    EXPECT_FALSE(m.CanRedo());
}

TEST_F(MapViewerModelTest, AnEditThatChangesNothingIsNotAStep) {
    MapViewerModel m = Model();
    m.Do({{{2, 1, 7}}, "prop"});
    m.Undo();
    m.Do({{{0, 0, 0}}, "same tile", true});
    EXPECT_FALSE(m.CanUndo());
    EXPECT_TRUE(m.CanRedo());
}

TEST_F(MapViewerModelTest, ANewPropCanBePlacedAtOnce) {
    MapViewerModel m = Model();
    const std::string path = f.Root() + "/data/props.json", before = Bytes(path);
    AssetForm form{false, 0, "Box.png", "CRATE", AssetForm::SOLID, 0, 0};
    ASSERT_TRUE(m.Save(form)) << m.statusLine;
    EXPECT_EQ(form.id, 600);
    EXPECT_NE(m.statusLine.find("600 CRATE"), std::string::npos) << m.statusLine;
    ASSERT_TRUE(m.Catalog().Find(600, false));
    EXPECT_TRUE(m.Do(MapEditor::Place(m.CurrentScene(), m.Catalog(), 600, 2, 1))) << m.statusLine;
    int copies = 0;
    for (const auto& e : fs::directory_iterator(folder / "backup"))
        if (e.path().filename().u8string().rfind("props_", 0) == 0) {
            ++copies;
            EXPECT_EQ(Bytes(e.path().u8string()), before);
        }
    EXPECT_EQ(copies, 1);

    form.name = "BIG CRATE";   // and changed again
    ASSERT_TRUE(m.Save(form)) << m.statusLine;
    EXPECT_EQ(form.id, 600);
    EXPECT_EQ(m.Catalog().Find(600, false)->label, "BIG CRATE");
    EXPECT_TRUE(m.CanUndo());   // the map's own steps stay
}

TEST_F(MapViewerModelTest, APropWithAProblemIsNotSaved) {
    MapViewerModel m = Model();
    const std::string path = f.Root() + "/data/props.json", before = Bytes(path);
    AssetForm form{false, 0, "Box.png", "", AssetForm::SOLID, 0, 0};
    EXPECT_FALSE(m.Save(form));
    EXPECT_EQ(Bytes(path), before);
    EXPECT_EQ(form.id, 0);
    form.name = "CRATE";
    f.Data("props.json", before.substr(0, 40));   // half-typed, and not noticed yet
    EXPECT_FALSE(m.Save(form));
    EXPECT_EQ(Bytes(path), before.substr(0, 40));
}

TEST_F(MapViewerModelTest, ANewMapCanBeOpenedAndEdited) {
    MapViewerModel m = Model();
    EXPECT_FALSE(m.Create({"E", 3, 3, 0}));
    ASSERT_TRUE(m.Create({"Study", 4, 3, 0})) << m.statusLine;
    EXPECT_EQ(m.CurrentScene().map, "E");   // the window opens it
    ASSERT_TRUE(m.Open("Study"));
    EXPECT_EQ(m.CurrentScene().w, 4);
    EXPECT_TRUE(m.Do({{{3, 2, 7}}, "a"})) << m.statusLine;
}

namespace {
MapEdit Grow(Margins m, std::vector<CellChange> cells = {}) { return {std::move(cells), "grew", true, m}; }
}  // namespace

TEST_F(MapViewerModelTest, GrowingChangesBothLayersInOneStep) {
    MapViewerModel m = Model();
    const std::string ground = f.Root() + "/maps/E_ground.csv";
    const std::string g0 = Bytes(ground), p0 = Bytes(f.PropsCsv("E"));
    m.Do({{{2, 1, 7}}, "prop"});
    ASSERT_TRUE(m.Do(Grow({1, 0, 0, 1}, {{0, 2, 0}}))) << m.statusLine;
    EXPECT_EQ(m.CurrentScene().w, 4);
    ASSERT_EQ(m.CurrentScene().h, 3);
    EXPECT_EQ(m.CurrentScene().ground[2], (std::vector<int>{0, -1, -1, -1}));
    EXPECT_EQ(m.CurrentScene().props[1], (std::vector<int>{-1, 103, 300, 7}));
    EXPECT_EQ(m.TakeShift(), glm::ivec2(1, 0));
    EXPECT_EQ(m.TakeShift(), glm::ivec2(0, 0));
    EXPECT_TRUE(m.Problems().empty()) << Texts(m);

    EXPECT_TRUE(m.Undo());   // once for both
    EXPECT_EQ(Bytes(ground), g0);
    EXPECT_EQ(m.CurrentScene().props[1], (std::vector<int>{103, 300, 7}));
    EXPECT_EQ(m.TakeShift(), glm::ivec2(-1, 0));
    EXPECT_TRUE(m.Redo());
    EXPECT_EQ(m.CurrentScene().w, 4);
    EXPECT_TRUE(m.UndoAll());
    EXPECT_EQ(Bytes(ground), g0);
    EXPECT_EQ(Bytes(f.PropsCsv("E")), p0);
    EXPECT_EQ(m.TakeShift(), glm::ivec2(0, 0));   // there and back
    EXPECT_TRUE(m.Redo());
    EXPECT_TRUE(m.Redo());
    EXPECT_FALSE(m.CanRedo());
    EXPECT_EQ(m.CurrentScene().w, 4);
}

TEST_F(MapViewerModelTest, HalfAGrowthIsNeverLeft) {
    const std::string ground = f.Root() + "/maps/E_ground.csv";
    for (const bool groundChanged : {true, false}) {
        f.Map("E", "0,0,0\n0,0,0\n", "-1,7,-1\n103,300,-1\n");
        MapViewerModel m = Model();
        const std::string changed = groundChanged ? ground : f.PropsCsv("E"), other = groundChanged ? f.PropsCsv("E") : ground;
        const std::string before = Bytes(other), outside = groundChanged ? "0,0,0\n0,0,-1\n" : "-1,-1,-1\n-1,-1,-1\n";
        std::ofstream(changed, std::ios::binary) << outside;
        EXPECT_FALSE(m.Do(Grow({0, 0, 1, 0})));
        EXPECT_EQ(Bytes(changed), outside);
        EXPECT_EQ(Bytes(other), before);
        EXPECT_FALSE(m.CanUndo());
        EXPECT_FALSE(m.CanRedo());
        EXPECT_EQ(m.CurrentScene().w, 3);

        // The same for undoing one: the growth can't be undone in one layer only.
        ASSERT_TRUE(m.Do(Grow({0, 0, 1, 0}))) << m.statusLine;
        const std::string grown = Bytes(other);
        std::ofstream(changed, std::ios::binary) << (groundChanged ? "0,0,0,0\n0,0,0,0\n" : "-1,-1,-1,-1\n-1,-1,-1,7\n");
        EXPECT_FALSE(m.Undo());
        EXPECT_EQ(Bytes(other), grown);
        EXPECT_FALSE(m.CanUndo());   // it needs both files as they were
        EXPECT_FALSE(m.CanRedo());
        EXPECT_EQ(m.CurrentScene().w, 4);
    }
}

TEST_F(MapViewerModelTest, WhatNamesTheCellsIsFound) {
    EXPECT_EQ(Model("E").NamedBy(), "");
    EXPECT_EQ(Model("T").NamedBy().find("5 warps in connections.txt"), 0u) << Model("T").NamedBy();
    f.Data("triggers.json", R"({"triggers": [{"id": "a", "on": "MapEntered", "then": [{"warp": "E 1 1"}]}]})");
    EXPECT_NE(Model("E").NamedBy().find("warp effect"), std::string::npos) << Model("E").NamedBy();
    f.Data("triggers.json", R"({"triggers": []})");
    f.Data("npcs.json", R"({"npcs": [{"id": 103, "texture": "Chief", "movement": {"type": "PATROL", "patrolPoints": [{"x": 1, "y": 1}]}}]})");
    EXPECT_NE(Model("E").NamedBy().find("patrol points of NPC 103"), std::string::npos) << Model("E").NamedBy();
    EXPECT_EQ(Model("W").NamedBy(), "");   // it isn't on this map
}

TEST_F(MapViewerModelTest, AWarpIsMadeWithTwoClicksInTwoMaps) {
    f.Map("P", "0,0,0\n0,0,0\n", "-1,-1,-1\n-1,-1,-1\n");
    f.Map("Q", "0,0,0\n0,0,0\n", "-1,990,-1\n-1,-1,-1\n");
    f.Connections("");
    MapViewerModel m = Model("P");
    EXPECT_FALSE(m.FinishWarp({1, 1}, true));   // nothing started
    ASSERT_TRUE(m.StartWarp({1, 0})) << m.statusLine;
    EXPECT_EQ(m.WarpFrom().map, "P");
    EXPECT_EQ(m.CurrentScene().props[0][1], 990);   // the new door
    m.Open("Q");
    ASSERT_TRUE(m.FinishWarp({1, 0}, true)) << m.statusLine;
    EXPECT_EQ(Bytes(f.Root() + "/maps/connections.txt"), "P 1 1 -> Q 1 1\nQ 1 1 -> P 1 1\n");
    EXPECT_EQ(m.WarpFrom().map, "");
    ASSERT_EQ(m.WarpsHere().size(), 2u);
    EXPECT_TRUE(m.Problems().empty() || Texts(m).find("990") == std::string::npos) << Texts(m);

    EXPECT_FALSE(m.StartWarp({1, 0}));   // one starts there already
    ASSERT_TRUE(m.RemoveWarp(m.WarpsHere()[0])) << m.statusLine;
    EXPECT_EQ(Bytes(f.Root() + "/maps/connections.txt"), "");
    EXPECT_TRUE(m.WarpsHere().empty());
}

TEST_F(MapViewerModelTest, AOneWayWarpLandsAnywhereAndNeedsNoDoor) {
    f.Map("P", "0,0,0\n0,0,0\n", "-1,-1,-1\n-1,-1,-1\n");
    f.Connections("");
    MapViewerModel m = Model("P");
    ASSERT_TRUE(m.StartWarp({0, 0}));
    ASSERT_TRUE(m.FinishWarp({2, 1}, false)) << m.statusLine;   // in the same map
    EXPECT_EQ(Bytes(f.Root() + "/maps/connections.txt"), "P 0 1 -> P 2 1\n");
    EXPECT_EQ(m.CurrentScene().props[1][2], -1);
}

TEST_F(MapViewerModelTest, UndoTakesBackAWarp) {
    f.Map("P", "0,0,0\n0,0,0\n", "-1,-1,-1\n-1,-1,-1\n");
    f.Connections("");
    MapViewerModel m = Model("P");
    ASSERT_TRUE(m.StartWarp({1, 0})) << m.statusLine;   // a new door: a step of the props layer
    ASSERT_TRUE(m.FinishWarp({2, 1}, false)) << m.statusLine;
    EXPECT_EQ(Bytes(f.Root() + "/maps/connections.txt"), "P 1 1 -> P 2 1\n");
    ASSERT_TRUE(m.Undo()) << m.statusLine;   // the warp first
    EXPECT_EQ(m.statusLine.rfind("undone: joined P 1,1 to P 2,1", 0), 0u) << m.statusLine;
    EXPECT_EQ(Bytes(f.Root() + "/maps/connections.txt"), "");
    EXPECT_TRUE(m.WarpsHere().empty());
    EXPECT_EQ(m.CurrentScene().props[0][1], 990);
    ASSERT_TRUE(m.Undo()) << m.statusLine;   // then the door
    EXPECT_EQ(m.CurrentScene().props[0][1], -1);
    ASSERT_TRUE(m.Redo());
    ASSERT_TRUE(m.Redo()) << m.statusLine;
    EXPECT_EQ(Bytes(f.Root() + "/maps/connections.txt"), "P 1 1 -> P 2 1\n");
    ASSERT_TRUE(m.RemoveWarp(m.WarpsHere()[0])) << m.statusLine;
    ASSERT_TRUE(m.Undo()) << m.statusLine;   // and a removal
    EXPECT_EQ(Bytes(f.Root() + "/maps/connections.txt"), "P 1 1 -> P 2 1\n");
    EXPECT_TRUE(m.UndoAll()) << m.statusLine;
    EXPECT_EQ(Bytes(f.Root() + "/maps/connections.txt"), "");
    EXPECT_EQ(m.CurrentScene().props[0][1], -1);
}

TEST_F(MapViewerModelTest, UndoTakesBackANewProp) {
    MapViewerModel m = Model();
    const std::string path = f.Root() + "/data/props.json", before = Bytes(path);
    AssetForm form{false, 0, "Box.png", "CRATE", AssetForm::SOLID, 0, 0};
    ASSERT_TRUE(m.Save(form)) << m.statusLine;
    ASSERT_TRUE(m.Do(MapEditor::Place(m.CurrentScene(), m.Catalog(), 600, 2, 1))) << m.statusLine;
    ASSERT_TRUE(m.Undo()) << m.statusLine;   // the placing
    ASSERT_TRUE(m.Undo()) << m.statusLine;   // the prop
    EXPECT_EQ(Bytes(path), before);
    EXPECT_FALSE(m.Catalog().Find(600, false));
    ASSERT_TRUE(m.Redo()) << m.statusLine;
    EXPECT_TRUE(m.Catalog().Find(600, false));

    // Changed by hand since: the step can't be taken back, and nothing is written.
    const std::string edited = Bytes(path) + " ";
    f.Data("props.json", edited);
    Touch("data/props.json");
    m.Poll();
    EXPECT_FALSE(m.CanUndo());
    EXPECT_FALSE(m.Undo());
    EXPECT_EQ(Bytes(path), edited);
}

TEST_F(MapViewerModelTest, NpcFieldChangeIsOneUndoStep) {
    MapViewerModel m = Model();
    const std::string npcs = f.Root() + "/data/npcs.json";
    const std::string before = Bytes(npcs);
    const auto then = nlohmann::ordered_json::parse(R"([{"set_flag": "met_chief"}])");
    ASSERT_TRUE(m.SetNpcField(103, "then", then)) << m.statusLine;
    EXPECT_EQ(m.NpcEntry(103)["then"], then);
    EXPECT_EQ(m.NpcEntry(103)["visibleIf"], nlohmann::ordered_json::parse(R"([{"flag": "x"}])"));   // the rest as it was
    EXPECT_FALSE(m.SetNpcField(103, "then", then));                           // the same: nothing written
    ASSERT_TRUE(m.SetNpcField(103, "visibleIf", nullptr)) << m.statusLine;     // null takes it out
    EXPECT_FALSE(m.NpcEntry(103).contains("visibleIf"));
    EXPECT_FALSE(m.SetNpcField(999, "name", "Nobody"));                       // no such NPC
    ASSERT_TRUE(m.Undo());
    ASSERT_TRUE(m.Undo());
    EXPECT_EQ(Bytes(npcs), before);
    ASSERT_TRUE(m.Redo());
    EXPECT_EQ(m.NpcEntry(103)["then"], then);
}

// A first conversation changes the person and dialogues.json, which may not be there yet: one undo step.
TEST_F(MapViewerModelTest, LettingThePlayerChooseIsOneStepOverBothFiles) {
    f.Data("npcs.json", R"({"npcs": [
  {"id": 103, "name": "Old man", "texture": "Chief", "dialogue": [{"lines": ["Tea?"]}]},
  {"id": 104, "texture": "Chief", "dialogue": [{"lines": ["A"]}, {"lines": ["B"]}]}
]})");
    const std::string npcs = f.Root() + "/data/npcs.json", dialogues = f.Root() + "/data/dialogues.json";
    std::filesystem::remove(std::filesystem::u8path(dialogues));
    const std::string before = Bytes(npcs);
    MapViewerModel m = Model();
    std::string tree;
    EXPECT_FALSE(m.LetThemChoose(104, &tree));
    EXPECT_NE(m.statusLine.find("They say other things at other moments"), std::string::npos) << m.statusLine;
    EXPECT_FALSE(m.LetThemChoose(999, &tree));
    EXPECT_EQ(Bytes(npcs), before);
    for (const std::string& had : {std::string(), std::string("{ \"dialogues\": [] }\n")}) {
        if (!had.empty()) f.Data("dialogues.json", had);
        ASSERT_TRUE(m.LetThemChoose(103, &tree)) << m.statusLine;
        EXPECT_EQ(tree, "old_man");
        EXPECT_EQ(m.NpcEntry(103)["dialogue"], "old_man");
        EXPECT_NE(Bytes(dialogues).find("\"lines\": [\"Tea?\"]"), std::string::npos) << Bytes(dialogues);
        EXPECT_FALSE(m.LetThemChoose(103, &tree));   // they have one now
        ASSERT_TRUE(m.Undo()) << m.statusLine;
        EXPECT_FALSE(m.CanUndo());
        EXPECT_EQ(Bytes(npcs), before);
        EXPECT_EQ(std::filesystem::exists(std::filesystem::u8path(dialogues)), !had.empty());
        if (!had.empty()) {
            EXPECT_EQ(Bytes(dialogues), had);
        }
    }
}

TEST_F(MapViewerModelTest, AnIdThatIsNoNumberHidesNoOtherNpc) {
    f.Data("npcs.json", R"({"npcs": [{"id": "x", "texture": "Chief"}, {"id": 103, "texture": "Chief", "sightRange": "x"}]})");
    MapViewerModel m = Model();
    EXPECT_EQ(m.NpcEntry(103)["sightRange"], "x");
    EXPECT_TRUE(m.NpcEntry(5).is_null());
}

TEST_F(MapViewerModelTest, StoryMomentRedrawsTheMap) {
    MapViewerModel m = Model();   // NPC 103 (visibleIf flag x) at 0,1
    auto drawn = [&] { return std::count_if(m.CurrentScene().sprites.begin(), m.CurrentScene().sprites.end(),
                                            [](const Sprite& s) { return s.id == 103; }); };
    EXPECT_EQ(drawn(), 1);
    m.SetStory([](const nlohmann::json&) { return false; });
    EXPECT_EQ(drawn(), 0);
    m.SetStory({});
    EXPECT_EQ(drawn(), 1);
}

TEST_F(MapViewerModelTest, NewPersonIsPlacedInOneStep) {
    MapViewerModel m = Model();
    const std::string npcs = f.Root() + "/data/npcs.json", props = f.Root() + "/maps/E_props.csv";
    const std::string npcsBefore = Bytes(npcs), propsBefore = Bytes(props);
    PersonForm form;
    form.name = "Janitor";
    form.texture = "Chief";
    int id = 0;
    ASSERT_TRUE(m.PlacePerson(NpcEditor::NewEntry(form), {2, 0}, &id)) << m.statusLine;
    EXPECT_EQ(id, 100);
    EXPECT_EQ(m.CurrentScene().props[0][2], 100);
    EXPECT_EQ(m.Catalog().Find(100, false)->label, "Janitor");
    EXPECT_EQ(m.NpcEntry(100)["name"], "Janitor");
    EXPECT_NE(m.statusLine.find("a new person, NPC 100 Janitor"), std::string::npos) << m.statusLine;
    ASSERT_TRUE(m.Undo()) << m.statusLine;   // one step takes back both files
    EXPECT_EQ(Bytes(npcs), npcsBefore);
    EXPECT_EQ(Bytes(props), propsBefore);
    EXPECT_FALSE(m.CanUndo());
    ASSERT_TRUE(m.Redo()) << m.statusLine;
    EXPECT_EQ(m.CurrentScene().props[0][2], 100);
    EXPECT_TRUE(m.NpcEntry(100).is_object());

    // Like this one: a copy with its own id and name; a cell that is taken writes nothing.
    const std::string now = Bytes(npcs);
    EXPECT_FALSE(m.PlacePerson(NpcEditor::LikeThis(m.NpcEntry(100), "Second janitor"), {1, 0}));   // the box is there
    EXPECT_EQ(Bytes(npcs), now);
    ASSERT_TRUE(m.PlacePerson(NpcEditor::LikeThis(m.NpcEntry(100), "Second janitor"), {2, 1}, &id)) << m.statusLine;
    EXPECT_EQ(id, 101);
    EXPECT_EQ(m.NpcEntry(101)["texture"], "Chief");
    EXPECT_TRUE(m.UndoAll()) << m.statusLine;
    EXPECT_EQ(Bytes(npcs), npcsBefore);
    EXPECT_EQ(Bytes(props), propsBefore);
}

TEST_F(MapViewerModelTest, UndoDoesntRenumberCellsThatAreNamedNow) {
    MapViewerModel m = Model();
    f.Connections("");
    ASSERT_TRUE(m.Do(Grow({1, 0, 0, 0}, {{0, 0, 0}})));
    f.Connections("E 0 0 -> W 0 0\n");
    Touch("maps/connections.txt");
    ASSERT_TRUE(m.Poll());
    EXPECT_FALSE(m.Undo());
    EXPECT_NE(m.statusLine.find("connections.txt"), std::string::npos) << m.statusLine;
    EXPECT_FALSE(m.UndoAll());
    EXPECT_EQ(m.CurrentScene().w, 4);
    EXPECT_TRUE(m.CanUndo());
}

TEST_F(MapViewerModelTest, ABuildCopyIsNotEditable) {
    std::ofstream(fs::u8path(f.Root()) / ".copied-by-build");
    MapViewerModel copy = Model();
    EXPECT_NE(copy.WhyNotEditable().find("build folder's copy"), std::string::npos) << copy.WhyNotEditable();
    EXPECT_NE(copy.WhyNotEditable().find("RPGENGINE_RESOURCE_DIR"), std::string::npos);
    const std::string before = Bytes(f.PropsCsv("E"));
    EXPECT_FALSE(copy.Do({{{2, 1, 7}}, "placed it"}));
    EXPECT_EQ(Bytes(f.PropsCsv("E")), before);
    copy.editCopy = true;   // --edit-copy
    EXPECT_EQ(copy.WhyNotEditable(), "");
}

namespace {
// Images with see-through and coloured pixels, so that drawing in a wrong order shows.
void WritePatterned(const std::string& path, int w, int h, uint32_t a, uint32_t b) {
    Rgba img = Rgba::Blank(w, h);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) img.px[static_cast<size_t>(y) * w + x] = (x + y) % 3 == 0 ? 0 : (x / 4 + y / 4) % 2 ? a : b;
    std::string error;
    ASSERT_TRUE(PngIO::SavePng(img, path, error)) << error;
}
}  // namespace

// After an edit only what changed is drawn again, and the picture is then the
// same, pixel for pixel, as the whole picture drawn again.
TEST_F(MapViewerModelTest, ThePartDrawnAgainIsTheWholePicture) {
    WritePatterned(f.Root() + "/props/Box.png", 16, 16, 0xFFC04010, 0x80FFFFFF);
    WritePatterned(f.Root() + "/npcs/Chief_Down.png", 16, 24, 0xFF2050C0, 0xC0F0E000);
    WritePatterned(f.Root() + "/props/Card.png", 16, 16, 0xFF10A040, 0xFF000000);
    f.Map("R", "0,0,0,0,0,0,0,0\n0,0,0,0,0,0,0,0\n0,0,0,0,0,0,0,0\n0,0,0,0,0,0,0,0\n0,0,0,0,0,0,0,0\n0,0,0,0,0,0,0,0\n",
          "-1,990,-1,-1,-1,-1,-1,-1\n-1,-1,-1,-1,7,-1,-1,-1\n-1,-1,-1,-1,-1,-1,-1,-1\n103,-1,-1,-1,7,-1,300,-1\n"
          "-1,-1,-1,-1,-1,-1,-1,-1\n-1,-1,-1,-1,-1,-1,-1,-1\n");
    f.Connections("R 1 1 -> E 0 0\nE 0 0 -> R 1 1\n");
    f.Data("zones.json", R"({"zones": [{"id": "hall", "map": "R", "x": 2, "y": 2, "w": 3, "h": 2}]})");
    MapViewerModel m = Model("R");
    m.options.legend = false;   // as the viewer draws it
    m.Redraw();
    m.TakeRedrawn();
    int parts = 0, checks = 0;
    auto check = [&](const std::string& when) {
        ++checks;
        parts += m.TakeRedrawn().has_value();
        const Rgba part = m.Picture();
        m.Redraw();
        m.TakeRedrawn();
        ASSERT_EQ(part.w, m.Picture().w) << when;
        ASSERT_EQ(part.h, m.Picture().h) << when;
        size_t differ = 0;
        for (size_t i = 0; i < part.px.size(); ++i) differ += part.px[i] != m.Picture().px[i];
        EXPECT_EQ(differ, 0u) << when << ": pixels that differ from the whole picture";
    };
    const MapCatalog& c = m.Catalog();
    const std::vector<std::pair<const char*, std::function<MapEdit(const Scene&)>>> edits = {
        {"a wall", [](const Scene& s) { return MapEditor::PaintWalls(s, {{3, 4}}); }},
        {"a prop over another's art", [&](const Scene& s) { return MapEditor::Place(s, c, 7, 4, 2); }},
        {"a person", [&](const Scene& s) { return MapEditor::Place(s, c, 103, 2, 5); }},
        {"an item", [&](const Scene& s) { return MapEditor::Place(s, c, 300, 7, 0); }},
        {"a prop moved", [&](const Scene& s) { return MapEditor::Move(s, c, {4, 1}, {5, 2}, true); }},
        {"a person deleted", [&](const Scene& s) { return MapEditor::Delete(s, c, 0, 3, true); }},
        {"no ground", [&](const Scene& s) { return MapEditor::PaintGround(s, c, MapEditor::NO_TILE, {{2, 2}, {3, 2}}); }},
        {"a wall by the door", [](const Scene& s) { return MapEditor::PaintWalls(s, {{2, 1}}); }},
    };
    for (const auto& [what, make] : edits) {
        ASSERT_TRUE(m.Do(make(m.CurrentScene()))) << what << ": " << m.statusLine;
        check(std::string("after ") + what);
        ASSERT_TRUE(m.Undo()) << what << ": " << m.statusLine;
        check(std::string("after undoing ") + what);
        ASSERT_TRUE(m.Redo()) << what << ": " << m.statusLine;
        check(std::string("after redoing ") + what);
    }
    EXPECT_GE(parts, checks * 2 / 3) << "most edits draw only a part";
}

// The data files are read again when their bytes change, even if their time stays the same.
TEST_F(MapViewerModelTest, DataIsReadAgainWhenItChangesInTheSameTick) {
    MapViewerModel m = Model();
    ASSERT_TRUE(m.Do(MapEditor::PaintWalls(m.CurrentScene(), {{2, 0}}))) << m.statusLine;
    EXPECT_EQ(m.Catalog().Find(9, false), nullptr);
    const fs::path props = fs::u8path(f.Root() + "/data/props.json");
    const auto time = fs::last_write_time(props);
    f.Data("props.json", R"({"props": [
            {"id": 7, "comment": "BOX", "textures": ["Box.png"], "offsetY": 24.0, "zIndex": 0.4, "dynamicZ": false, "walkable": false},
            {"id": 9, "comment": "BOX TOO", "textures": ["Box.png"], "zIndex": 0.4, "dynamicZ": false, "walkable": false},
            {"id": 990, "comment": "DOOR", "walkable": false},
            {"id": 999, "comment": "WALL", "walkable": false}]})");
    fs::last_write_time(props, time);   // saved in the same tick of the clock
    ASSERT_TRUE(m.Undo()) << m.statusLine;
    ASSERT_NE(m.Catalog().Find(9, false), nullptr);
    ASSERT_TRUE(m.Do(MapEditor::Place(m.CurrentScene(), m.Catalog(), 9, 2, 0))) << m.statusLine;
    EXPECT_EQ(m.CurrentScene().props[0][2], 9);
}

TEST_F(MapViewerModelTest, HistoryListsEachStepAndGoesBackToAnyOfThem) {
    f.Map("P", "0,0,0\n0,0,0\n", "-1,-1,-1\n-1,-1,-1\n");
    f.Connections("");
    MapViewerModel m = Model("P");
    const std::string props = Bytes(f.PropsCsv("P")), ground = Bytes(f.Root() + "/maps/P_ground.csv");
    EXPECT_TRUE(m.History().empty());
    ASSERT_TRUE(m.Do({{{0, 0, 7}}, "a box"}));
    ASSERT_TRUE(m.Do({{{1, 1, -1}}, "a hole", true}));
    ASSERT_TRUE(m.StartWarp({2, 0})) << m.statusLine;            // a door: the props layer
    ASSERT_TRUE(m.FinishWarp({0, 1}, false)) << m.statusLine;    // connections.txt: the journal
    auto whats = [&] {
        std::vector<std::string> out;
        for (const auto& s : m.History()) out.push_back(s.what + (s.done ? "" : " (undone)"));
        return out;
    };
    const auto all = whats();
    ASSERT_EQ(all.size(), 4u);
    EXPECT_EQ(all[0], "a box");
    EXPECT_EQ(all[1], "a hole");
    EXPECT_NE(all[2], "a change");   // the door's own words
    EXPECT_EQ(all[3], "joined P 2,1 to P 0,1, one way");

    ASSERT_TRUE(m.StepTo(1)) << m.statusLine;   // back to just after the box
    EXPECT_EQ(whats(), (std::vector<std::string>{"a box", "a hole (undone)", all[2] + " (undone)",
                                                 all[3] + " (undone)"}));
    EXPECT_EQ(m.CurrentScene().props[0][0], 7);
    EXPECT_EQ(m.CurrentScene().ground[1][1], 0);
    EXPECT_EQ(Bytes(f.Root() + "/maps/connections.txt"), "");
    ASSERT_TRUE(m.StepTo(4)) << m.statusLine;   // and forward again
    EXPECT_EQ(Bytes(f.Root() + "/maps/connections.txt"), "P 2 1 -> P 0 1\n");
    EXPECT_EQ(m.History().back().done, true);
    ASSERT_TRUE(m.StepTo(0)) << m.statusLine;   // the files as they were read
    EXPECT_EQ(Bytes(f.PropsCsv("P")), props);
    EXPECT_EQ(Bytes(f.Root() + "/maps/P_ground.csv"), ground);
    EXPECT_EQ(m.History().size(), 4u);   // all can be done again
}
