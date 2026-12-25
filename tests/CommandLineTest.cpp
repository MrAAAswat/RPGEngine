// Arguments of the map commands.
#include "CommandLine.hpp"

#include <gtest/gtest.h>

namespace {
const std::vector<ToolSpec> SPECS = {
    {"--map-image", 1, 1, {"--plain", "--no-grade"}, {"--out", "--scale", "--camera"}},
    {"--map-palette", 0, 0, {"--no-grade"}, {"--out", "--scale"}},
};
ParsedArgs Parse(const std::vector<std::string>& args) { return ParseCommandLine(args, SPECS); }
}  // namespace

TEST(CommandLineTest, FlagsWithAndWithoutValues) {
    const ParsedArgs a = Parse({"--map-image", "--plain", "NTUT", "--out", "x y.png", "--scale", "4"});
    EXPECT_EQ(a.error, "");
    EXPECT_EQ(a.tool, "--map-image");
    EXPECT_EQ(a.positional, std::vector<std::string>{"NTUT"});
    EXPECT_EQ(a.flags.count("--plain"), 1u);
    EXPECT_EQ(a.flags.count("--no-grade"), 0u);
    EXPECT_EQ(a.flags.at("--out"), "x y.png");
    EXPECT_EQ(a.flags.at("--scale"), "4");
}

TEST(CommandLineTest, OtherCommandsAreNotOurs) {
    EXPECT_EQ(Parse({}).tool, "");
    const ParsedArgs a = Parse({"--script", "x.play"});
    EXPECT_EQ(a.tool, "");
    EXPECT_EQ(a.error, "");
}

TEST(CommandLineTest, MistakesNameTheFlag) {
    EXPECT_EQ(Parse({"--map-image", "NTUT", "--out"}).error, "--map-image: --out needs a value");
    EXPECT_EQ(Parse({"--map-image", "NTUT", "--out", "--plain"}).error, "--map-image: --out needs a value");
    EXPECT_EQ(Parse({"--map-image", "NTUT", "--plian"}).error, "--map-image: unknown option --plian");
    EXPECT_EQ(Parse({"--map-palette", "--plain"}).error, "--map-palette: unknown option --plain");
    EXPECT_EQ(Parse({"--map-image"}).error, "--map-image: missing argument");
    EXPECT_EQ(Parse({"--map-image", "a", "b"}).error, "--map-image: unexpected argument \"b\"");
}

TEST(CommandLineTest, ScaleIsOneToEight) {
    for (const char* bad : {"0", "9", "-1", "x", "2x", "1.5", "", "99999999999999"})
        EXPECT_EQ(Parse({"--map-image", "NTUT", "--scale", bad}).error, "--map-image: --scale needs a number 1..8") << bad;
    EXPECT_EQ(Parse({"--map-image", "NTUT", "--scale", "8"}).error, "");
}

TEST(CommandLineTest, CellsAreTwoNumbers) {
    EXPECT_EQ(Parse({"--map-image", "NTUT", "--camera", "12,7"}).flags.at("--camera"), "12,7");
    EXPECT_EQ(ParseCell("12,7"), (std::pair{12, 7}));
    for (const char* bad : {"12", "12,", ",7", "a,b", "1,2,3", "-1,2", "", "1 2", "99999,1"})
        EXPECT_EQ(Parse({"--map-image", "NTUT", "--camera", bad}).error, "--map-image: --camera needs a cell, such as 12,7") << bad;
}

TEST(CommandLineTest, SelectIsTwoCells) {
    const std::vector<ToolSpec> specs = {{"--map-view", 1, 1, {"--edit"}, {"--select"}}};
    const ParsedArgs cells = ParseCommandLine({"--map-view", "Class12F", "--edit", "--select", "3,3:8,6"}, specs);
    ASSERT_EQ(cells.error, "");
    std::pair<int, int> a, b;
    ASSERT_TRUE(ParseCellRect(cells.flags.at("--select"), a, b));
    EXPECT_EQ(a, (std::pair{3, 3}));
    EXPECT_EQ(b, (std::pair{8, 6}));
    ASSERT_TRUE(ParseCellRect("4,5", a, b));   // one cell
    EXPECT_EQ(a, b);
    EXPECT_FALSE(ParseCellRect("seal_explained", a, b));
    EXPECT_EQ(ParseCommandLine({"--map-view", "NTUT", "--select", "seal_explained"}, specs).error, "");   // a story id
    for (const char* bad : {"3,3:8", "3:8,6", "3,3:8,6:1,1", "3,3,8,6"})
        EXPECT_EQ(ParseCommandLine({"--map-view", "NTUT", "--select", bad}, specs).error,
                  "--map-view: --select needs cells, such as 3,3:8,6, or a story id") << bad;
}

TEST(CommandLineTest, PropIsAnId) {
    const std::vector<ToolSpec> specs = {{"--map-view", 1, 1, {"--edit"}, {"--prop", "--tile"}}};
    EXPECT_EQ(ParseCommandLine({"--map-view", "NTUT", "--tile", "0"}, specs).error, "");
    EXPECT_EQ(ParseCommandLine({"--map-view", "NTUT", "--tile", "x"}, specs).error, "--map-view: --tile needs an id, such as 564");
    EXPECT_EQ(ParseCommandLine({"--map-view", "NTUT", "--edit", "--prop", "564"}, specs).error, "");
    for (const char* bad : {"x", "", "-5", "1.5", "99999999999"})
        EXPECT_EQ(ParseCommandLine({"--map-view", "NTUT", "--prop", bad}, specs).error, "--map-view: --prop needs an id, such as 564") << bad;
}

TEST(CommandLineTest, BenchIsACount) {
    const std::vector<ToolSpec> specs = {{"--map-view", 1, 1, {"--edit"}, {"--bench"}}};
    const ParsedArgs args = ParseCommandLine({"--map-view", "NTUT", "--edit", "--bench", "20"}, specs);
    EXPECT_EQ(args.error, "");
    EXPECT_EQ(args.flags.at("--bench"), "20");
    for (const char* bad : {"0", "x", "-3", "2.5", "100000"})
        EXPECT_EQ(ParseCommandLine({"--map-view", "NTUT", "--bench", bad}, specs).error,
                  "--map-view: --bench needs a number of rounds, 1..9999, such as 20")
            << bad;
    EXPECT_NE(ParseCommandLine({"--map-view", "NTUT", "--bench"}, specs).error, "");
}

TEST(CommandLineTest, EditCopyIsAFlag) {
    const std::vector<ToolSpec> specs = {
        {"--map-view", 1, 1, {"--edit", "--edit-copy"}, {"--screenshot", "--at", "--camera", "--prop", "--tile"}}};
    const ParsedArgs args = ParseCommandLine({"--map-view", "Platform", "--edit-copy"}, specs);
    EXPECT_EQ(args.error, "");
    EXPECT_EQ(args.flags.count("--edit-copy"), 1u);
    EXPECT_NE(ParseCommandLine({"--map-view", "Platform", "--edit-copy", "yes"}, specs).error, "");   // takes no value
}

TEST(CommandLineTest, ToolIsAKnownTool) {
    const std::vector<ToolSpec> specs = {{"--map-view", 1, 1, {"--edit"}, {"--screenshot", "--at", "--tool"}}};
    for (const char* tool : {"select", "place", "ground", "walls", "warp", "zone"})
        EXPECT_EQ(ParseCommandLine({"--map-view", "Class12F", "--tool", tool, "--at", "1,3", "--screenshot", "z.png"}, specs).error, "")
            << tool;
    for (const char* bad : {"zones", "Zone", "erase", ""})
        EXPECT_EQ(ParseCommandLine({"--map-view", "Class12F", "--tool", bad}, specs).error,
                  "--map-view: --tool needs one of select, place, ground, walls, warp, zone")
            << bad;
}

TEST(CommandLineTest, WindowSizeParses) {
    EXPECT_EQ(ParseWindowSize("1920x1080"), std::make_pair(1920, 1080));
    EXPECT_EQ(ParseWindowSize("640X360"), std::make_pair(640, 360));
}

TEST(CommandLineTest, WindowSizeRejectsMalformed) {
    for (const char* bad : {"0x720", "1920", "axb", "1920x", "x1080", "-5x5", "1920x1080x2", "99999x720", ""})
        EXPECT_FALSE(ParseWindowSize(bad).has_value()) << bad;
}
