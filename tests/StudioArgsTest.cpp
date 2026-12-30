// The Studio's command line: paths start from the caller's folder, whatever folder it then works in.
#include "StudioArgs.hpp"
#include "TestHelpers.hpp"

#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;
using Words = std::vector<std::string>;

namespace {
#ifdef _WIN32
const std::string C = "C:/c";
#else
const std::string C = "/c";
#endif
Words Args(const Words& args) {
    const auto call = StudioArgs::Read(args, C);
    EXPECT_EQ(call.error, "");
    return call.args;
}
}  // namespace

TEST(StudioArgsTest, TakesTheGameOut) {
    const auto call = StudioArgs::Read({"--game", "g/", "--check", "--full"}, C);
    EXPECT_EQ(call.game, C + "/g");
    EXPECT_EQ(call.args, (Words{"--check", "--full"}));
    EXPECT_EQ(StudioArgs::Read({"--check", "--game", "../x"}, C + "/d").game, C + "/x");
    EXPECT_EQ(StudioArgs::Read({}, C).game, "");
}

TEST(StudioArgsTest, PathsStartAtTheCaller) {
    EXPECT_EQ(Args({"--script", "a b/s.play"}), (Words{"--script", C + "/a b/s.play", "--out", C + "/playtest/s"}));
    EXPECT_EQ(Args({"--script", "s.play", "--out", "o"}), (Words{"--script", C + "/s.play", "--out", C + "/o"}));
    EXPECT_EQ(Args({"--map-view", "Room1", "--screenshot", "x.png"}), (Words{"--map-view", "Room1", "--screenshot", C + "/x.png"}));
    for (const char* flag : {"--import", "--overlay-shot", "--to"}) EXPECT_EQ(Args({flag, "p"}), (Words{flag, C + "/p"}));
    for (const char* tool : {"--check", "--schema", "--story-report", "--story-scripts", "--new", "--export"})
        EXPECT_EQ(Args({tool, "p"}), (Words{tool, C + "/p"}));
    EXPECT_EQ(Args({"--compare-dumps", "a", "b", "--max-pixels", "3"}), (Words{"--compare-dumps", C + "/a", C + "/b", "--max-pixels", "3"}));
    EXPECT_EQ(Args({"--new", "p", "--title", "A/B"}), (Words{"--new", C + "/p", "--title", "A/B"}));
}

TEST(StudioArgsTest, NamesStayNames) {
    for (const Words& args : {Words{"--map-image", "Room1", "--scale", "2", "--camera", "3,4"}, Words{"--map-text", "Room1"},
                              Words{"--map-view", "Room1", "--reveal", "map:Room1#/1/2", "--select", "dialogue:a#/nodes/b"},
                              Words{"--story-script", "solved", "--play"}, Words{"--window", "1920x1080", "--overlay-pane", "Story"}})
        EXPECT_EQ(Args(args), args);
    EXPECT_EQ(Args({"--map-view", "maps/Room1_props.csv"}), (Words{"--map-view", C + "/maps/Room1_props.csv"}));
}

TEST(StudioArgsTest, AMissingPathIsSaid) {
    EXPECT_EQ(StudioArgs::Read({"--game"}, C).error, "--game needs a game's folder");
    EXPECT_EQ(StudioArgs::Read({"--script"}, C).error, "--script needs a path");
}

TEST(StudioArgsTest, AGamesFolderOrItsResources) {
    const fs::path dir = fs::temp_directory_path() / "studio_args";
    fs::remove_all(dir);
    fs::create_directories(dir / "Resources" / "data");
    const std::string folder = dir.generic_u8string();
    std::string error;
    EXPECT_EQ(StudioArgs::ResourcesOf(folder, error), "");
    EXPECT_EQ(error, folder + " isn't a game's folder: it has no Resources/data/game.json");
    EXPECT_EQ(StudioArgs::ResourcesOf(folder + "/none", error), "");
    EXPECT_EQ(error, "there is no folder " + folder + "/none");
    std::ofstream(dir / "Resources" / "data" / "game.json") << "{}";
    EXPECT_EQ(StudioArgs::ResourcesOf(folder, error), folder + "/Resources");
    EXPECT_EQ(StudioArgs::ResourcesOf(folder + "/Resources", error), folder + "/Resources");
    fs::remove_all(dir);
}
