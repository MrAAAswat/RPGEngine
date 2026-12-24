// --map-image and --map-palette: targets, output files, messages, exit codes.
#include "MapFixture.hpp"
#include "ResourcePaths.hpp"

#include <chrono>
#include <fstream>
#include <sstream>

namespace fs = std::filesystem;

namespace {

class MapCommandTest : public ::testing::Test {
protected:
    void SetUp() override {
        f.WritePngs();
        out = fs::u8path(f.Root()) / "out";
    }
    int Image(const std::string& target, std::map<std::string, std::string> flags, const std::string& root) {
        text.str("");
        return ContentTools::MapImageCommand({"--map-image", {target}, std::move(flags), ""}, text, root);
    }
    bool Has(const std::string& s) const { return text.str().find(s) != std::string::npos; }
    Fixture f;
    fs::path out;
    std::ostringstream text;
};

const std::vector<std::string> NAMES = {"NTUT", "StartLab", "wood", "woodB1"};

}  // namespace

TEST_F(MapCommandTest, TargetFromWindowsPathWithSpaces) {
    EXPECT_EQ(ContentTools::MapTargetName("C:\\Users\\me\\My Maps\\Resources\\maps\\NTUT_props.csv", NAMES), "NTUT");
}

TEST_F(MapCommandTest, TargetFromPngAndGround) {
    EXPECT_EQ(ContentTools::MapTargetName("NTUT", NAMES), "NTUT");
    EXPECT_EQ(ContentTools::MapTargetName("Resources/maps/StartLab_ground.csv", NAMES), "StartLab");
    EXPECT_EQ(ContentTools::MapTargetName("mapview/wood.png", NAMES), "wood");
    for (const char* bad : {"src/App.cpp", "palette.png", "", "NTUT_other.csv", "ntut_props", "maps/"})
        EXPECT_EQ(ContentTools::MapTargetName(bad, NAMES), "") << bad;
}

TEST_F(MapCommandTest, NonMapTargetExits2WithCmakeHint) {
    EXPECT_EQ(Image("src/App.cpp", {}, f.Root()), 2);
    EXPECT_EQ(text.str(),
              "map-image: \"src/App.cpp\" is not a map; open a Resources/maps/<Name>_ground.csv or _props.csv\n"
              "(to build the game, use: cmake --build build -j4)\n");
}

TEST_F(MapCommandTest, AMisspelledMapGetsTheClosestName) {
    f.Map("Office", "0,0\n", "-1,7\n");
    EXPECT_EQ(Image("Offise", {}, f.Root()), 2);
    EXPECT_EQ(text.str(), "map-image: there is no map \"Offise\"; did you mean \"Office\"?\n");
    EXPECT_EQ(Image("maps/office_props.csv", {}, f.Root()), 2);
    EXPECT_EQ(text.str(), "map-image: there is no map \"office\"; did you mean \"Office\"?\n");
}

TEST_F(MapCommandTest, ClosestNameOnlyWhenItIsClose) {
    EXPECT_EQ(ContentTools::ClosestName("StartTwon", {"StartLab", "StartTown"}), "StartTown");
    EXPECT_EQ(ContentTools::ClosestName("ntut", NAMES), "NTUT");
    for (const char* far : {"", "X", "App.cpp", "palette", "wo"}) EXPECT_EQ(ContentTools::ClosestName(far, NAMES), "") << far;
}

TEST_F(MapCommandTest, WarpProblemsPointAtConnections) {
    f.Map("E", "0,0\n", "-1,990\n");
    f.Connections("E 0 0 -> Nowhere 1 1\n");
    EXPECT_EQ(Image("E", {{"--out", (out / "E.png").generic_u8string()}}, f.Root()), 1);
    EXPECT_TRUE(Has("/maps/connections.txt:1:10: error: E 0 0 -> Nowhere 1 1: there is no map \"Nowhere\"\n")) << text.str();
}

TEST_F(MapCommandTest, ExitCode1OnErrorsButPngWritten) {
    const std::string png = (out / "T.png").generic_u8string();
    EXPECT_EQ(Image("T", {{"--out", png}}, f.Root()), 1);
    EXPECT_TRUE(fs::exists(fs::u8path(png)));
    EXPECT_TRUE(Has("/maps/T_props.csv:2:5: error: unknown id 5620 at T (x 1, y 1) = line 2, field 2\n")) << text.str();
    EXPECT_TRUE(Has("map-image: T 4x3 -> " + png + " (")) << text.str();
    EXPECT_TRUE(Has(" ms)\n"));
}

TEST_F(MapCommandTest, CameraSaysWhatTheScreenShows) {
    f.Map("E", "0,0\n", "-1,7\n");
    const std::string png = (out / "E.png").generic_u8string();
    EXPECT_EQ(Image("E", {{"--out", png}, {"--camera", "1,0"}}, f.Root()), 0) << text.str();
    EXPECT_TRUE(Has("map-image: with the player at 1,0, the screen shows x 0-1, y 0-0\n")) << text.str();
}

TEST_F(MapCommandTest, CleanMapExits0) {
    f.Map("E", "0,0\n", "-1,7\n");
    const std::string png = (out / "E.png").generic_u8string();
    EXPECT_EQ(Image("E", {{"--out", png}}, f.Root()), 0) << text.str();
    EXPECT_TRUE(Has(", 0 errors, 0 warnings, ")) << text.str();
}

// A game folder without pictures of its own takes them from the folder its
// assets-from.txt names, as the game and the map viewer do.
TEST_F(MapCommandTest, ImagesComeFromTheAssetsFromFolder) {
    f.Map("E", "0,0\n", "-1,7\n");
    const fs::path root = fs::u8path(f.Root()), main = root / "main";
    fs::create_directories(main);
    for (const char* folder : {"tiles", "props", "npcs"}) fs::rename(root / folder, main / folder);
    const std::string png = (out / "E.png").generic_u8string();
    EXPECT_EQ(Image("E", {{"--out", png}}, f.Root()), 1);
    EXPECT_TRUE(Has("Box.png")) << text.str();
    std::ofstream(root / "assets-from.txt") << "main\n";
    EXPECT_EQ(Image("E", {{"--out", png}}, f.Root()), 0) << text.str();
    EXPECT_TRUE(Has(", 0 errors, 0 warnings, ")) << text.str();
}

TEST_F(MapCommandTest, BrokenDataFilesAreReportedWithTheirPath) {
    f.Map("E", "0,0\n", "-1,7\n");
    f.Data("tiles.json", R"({"tiles": [{"id": 0, "texture": "Grass1.png", "yOffset": "x"}]})");
    EXPECT_EQ(Image("E", {{"--out", (out / "E.png").generic_u8string()}}, f.Root()), 1);
    EXPECT_TRUE(Has("/data/tiles.json:1:1: error: tile 0: yOffset: must be a number\n")) << text.str();
}

TEST_F(MapCommandTest, UnwritableOutputFails) {
    std::ofstream(out) << "a file, not a folder";
    EXPECT_EQ(Image("T", {{"--out", (out / "T.png").generic_u8string()}}, f.Root()), 1);
    EXPECT_TRUE(Has("map-image: can't")) << text.str();
}

TEST_F(MapCommandTest, AllSkipsGenerated) {
    f.Map("E", "0,0\n", "-1,7\n");
    f.Map("GENERATED_CAVE", "0,0\n", "-1,7\n");
    Image("all", {{"--out", out.generic_u8string()}}, f.Root());
    EXPECT_TRUE(Has("map-image: skipped GENERATED_CAVE (made by MapGenerator when you enter it)\n")) << text.str();
    std::vector<std::string> files;
    for (const auto& e : fs::directory_iterator(out)) files.push_back(e.path().filename().u8string());
    std::sort(files.begin(), files.end());
    EXPECT_EQ(files, (std::vector<std::string>{"E.png", "T.png", "X.png", "palette.png"}));
}

TEST_F(MapCommandTest, PaletteIsRefreshedWhenAnImageChanges) {
    f.Map("E", "0,0\n", "-1,7\n");
    const std::map<std::string, std::string> flags = {{"--out", out.generic_u8string()}};
    Image("all", flags, f.Root());
    EXPECT_TRUE(Has("map-palette: 1 tile, 4 props, 3 NPCs, 1 item -> ")) << text.str();
    Image("all", flags, f.Root());
    EXPECT_FALSE(Has("map-palette:")) << text.str();   // up to date
    const auto later = fs::file_time_type::clock::now() + std::chrono::hours(1);
    fs::last_write_time(fs::u8path(f.Root()) / "props" / "Box.png", later);
    Image("all", flags, f.Root());
    EXPECT_TRUE(Has("map-palette:"));
}

TEST_F(MapCommandTest, PaletteCommand) {
    const std::string png = (out / "p.png").generic_u8string();
    const int code = ContentTools::MapPaletteCommand({"--map-palette", {}, {{"--out", png}}, ""}, text, f.Root());
    EXPECT_EQ(code, 1);   // the fixture's NPC 105 has no sprite
    EXPECT_TRUE(Has("map-palette: 1 tile, 4 props, 3 NPCs, 1 item -> " + png + " (2048x")) << text.str();
    EXPECT_TRUE(Has("/data/npcs.json:")) << text.str();
    EXPECT_TRUE(fs::exists(fs::u8path(png)));
}
