// Play from here: the script the map viewer writes, the cells it refuses, and
// starting a program without waiting for it.
#include "PlayFromHere.hpp"
#include "ContentTools.hpp"
#include "MapCatalog.hpp"
#include "MapPreview.hpp"
#include "PlayScript.hpp"
#include "PngIO.hpp"
#include "ProcessLauncher.hpp"
#include "ResourcePaths.hpp"
#include "TestHelpers.hpp"
#include <gtest/gtest.h>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <thread>

using json = nlohmann::json;
namespace fs = std::filesystem;
using Kind = PlayCommand::Kind;

namespace {

// The start tests/play/from_here.play is written for.
PlayStart CheckedInStart() {
    PlayStart start;
    start.map = "ExamOffice";
    start.x = 8;
    start.y = 7;
    start.flags = {"took_case_file"};
    return start;
}

std::string ReadText(const fs::path& path) {
    std::ifstream f(path, std::ios::binary);
    std::ostringstream text;
    text << f.rdbuf();
    std::string s = text.str(), out;
    for (char c : s)
        if (c != '\r') out += c;   // a checkout may have CRLF
    return out;
}

const PlayCommand* FindDo(const PlayScript& script) {
    for (const auto& cmd : script.commands)
        if (cmd.kind == Kind::DO) return &cmd;
    return nullptr;
}

}  // namespace

TEST(PlayFromHereTest, ScriptParsesWithTheGamesParser) {
    InitDatabasesOnce();
    const ContentTools::GameRuleSet game;
    PlayStart start = CheckedInStart();
    start.flags.insert("met_ta1");
    start.items["StudentCard"] = 1;
    for (const auto ending : {PlayFromHere::Ending::PLAY, PlayFromHere::Ending::CHECK}) {
        const PlayScript script = ParsePlayScript(PlayFromHere::Script(start, ending), "here.play");
        ASSERT_TRUE(script.errors.empty()) << script.errors[0];
        ASSERT_FALSE(script.commands.empty());
        EXPECT_EQ(script.commands.back().kind == Kind::PLAY, ending == PlayFromHere::Ending::PLAY);
        const PlayCommand* moment = FindDo(script);
        ASSERT_NE(moment, nullptr);
        std::vector<std::string> errors;
        game.Get().ParseEffects(moment->value, "do", errors);
        EXPECT_TRUE(errors.empty()) << errors[0];
    }
}

TEST(PlayFromHereTest, RefusesAWall) {
    Scene scene;
    scene.map = "Room";
    scene.w = 3;
    scene.h = 2;
    scene.blocked = {0, 1, 0,
                     0, 0, 0};
    scene.markers.push_back({Marker::WARP_FROM, 2, 0, "Hall 4,5"});
    PlayStart start;
    start.map = "Room";
    auto at = [&](int x, int y) {
        start.x = x;
        start.y = y;
        return PlayFromHere::Problem(start, scene);
    };
    EXPECT_EQ(at(0, 0), "");
    EXPECT_EQ(at(2, 1), "");
    EXPECT_NE(at(1, 0).find("can't stand on Room 1,0"), std::string::npos) << at(1, 0);
    EXPECT_NE(at(2, 0).find("a door to Hall 4,5"), std::string::npos) << at(2, 0);
    EXPECT_NE(at(3, 0).find("outside"), std::string::npos);
    EXPECT_NE(at(0, -1).find("outside"), std::string::npos);
    scene.readable = false;
    EXPECT_NE(at(0, 0).find("can't be read"), std::string::npos);

    // The checked-in script's cell is one the player can stand on.
    std::vector<std::string> errors;
    const MapCatalog catalog = MapCatalog::Load(ResourcePaths::Root(), errors);
    ASSERT_TRUE(errors.empty()) << errors[0];
    PngIO images;
    const Scene exam = MapPreview::Build("ExamOffice", catalog, images, ContentTools::ReadWarps(ResourcePaths::Root(), nullptr));
    EXPECT_EQ(PlayFromHere::Problem(CheckedInStart(), exam), "");
    PlayStart wall = CheckedInStart();
    wall.x = wall.y = 0;   // the corner of the room
    EXPECT_NE(PlayFromHere::Problem(wall, exam), "");
}

TEST(PlayFromHereTest, FlagsComeBeforeTheWarp) {
    PlayStart start = CheckedInStart();
    start.flags = {"b_flag", "a_flag"};
    start.items["StudentCard"] = 2;
    const PlayScript script = ParsePlayScript(PlayFromHere::Script(start), "here.play");
    ASSERT_TRUE(script.errors.empty()) << script.errors[0];
    // A new game first: title, New game, the overworld; then the moment and the place in one step.
    ASSERT_GE(script.commands.size(), 5u);
    EXPECT_EQ(script.commands[0].kind, Kind::WAIT_UNTIL);
    EXPECT_EQ(script.commands[0].value, "TITLE");
    EXPECT_EQ(script.commands[1].kind, Kind::PRESS);
    EXPECT_EQ(script.commands[2].value, "OVERWORLD");
    EXPECT_EQ(script.commands[3].kind, Kind::DO);
    EXPECT_EQ(script.commands[3].value, json::parse(R"([{"set_flag": "a_flag"}, {"set_flag": "b_flag"},
        {"give_item": {"item": "StudentCard", "count": 2}}, {"warp": "ExamOffice 8 7"}])"));
    EXPECT_EQ(script.commands[4].kind, Kind::PLAY);
    EXPECT_EQ(PlayFromHere::FileName(start), "ExamOffice_8_7.play");
}

TEST(PlayFromHereTest, CheckedInScriptIsWhatTheEditorWrites) {
    // CI runs tests/play/from_here.play: the editor's script, with checks where `play` is.
    const fs::path file = fs::u8path(DEV_RESOURCE_DIR).parent_path() / "tests" / "play" / "from_here.play";
    ASSERT_TRUE(fs::exists(file)) << file.u8string();
    EXPECT_EQ(ReadText(file), PlayFromHere::Script(CheckedInStart(), PlayFromHere::Ending::CHECK))
        << "regenerate tests/play/from_here.play from PlayFromHere::Script(..., CHECK)";
}

TEST(ProcessLauncherTest, QuotesArgumentsAsWindowsReadsThem) {
    EXPECT_EQ(ProcessLauncher::QuoteArgument("plain"), "plain");
    EXPECT_EQ(ProcessLauncher::QuoteArgument(""), "\"\"");
    EXPECT_EQ(ProcessLauncher::QuoteArgument("C:\\My Maps\\a.play"), "\"C:\\My Maps\\a.play\"");
    EXPECT_EQ(ProcessLauncher::QuoteArgument("say \"hi\""), "\"say \\\"hi\\\"\"");
    EXPECT_EQ(ProcessLauncher::QuoteArgument("C:\\dir with space\\"), "\"C:\\dir with space\\\\\"");
    const std::string self = ProcessLauncher::SelfPath();
    ASSERT_FALSE(self.empty());
    EXPECT_TRUE(fs::exists(fs::u8path(self))) << self;
}

TEST(ProcessLauncherTest, StartsAProgramAndDoesNotWait) {
    const fs::path dir = fs::temp_directory_path() / "rpgengine_launcher test";   // a space, quoted
    fs::create_directories(dir);
    const fs::path log = dir / "out.log";
    fs::remove(log);
    // This test program lists its own tests into the log.
    const std::string error = ProcessLauncher::Launch(
        ProcessLauncher::SelfPath(), {"--gtest_list_tests", "--gtest_filter=ProcessLauncherTest.*"}, log.u8string());
    ASSERT_EQ(error, "");
    std::string text;
    for (int waited = 0; waited < 20000 && text.find("StartsAProgramAndDoesNotWait") == std::string::npos; waited += 50) {
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        text = ReadText(log);
    }
    EXPECT_NE(text.find("StartsAProgramAndDoesNotWait"), std::string::npos) << text;
    EXPECT_NE(ProcessLauncher::Launch((dir / "no such program").u8string(), {}, log.u8string()), "");
    std::this_thread::sleep_for(std::chrono::milliseconds(200));   // let the child let go of the log
    std::error_code ec;
    fs::remove_all(dir, ec);
}

TEST(ProcessLauncherTest, AJobSaysWhenItEndedAndWhatItWrote) {
    const auto file = std::filesystem::temp_directory_path() / std::filesystem::u8path("job_中文.txt");
    std::string error;
    const auto wait = [](Job& job) {
        for (int i = 0; i < 600 && !job.Done(); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(50));
        return job.Done();
    };
    const auto good = ProcessLauncher::Run(ProcessLauncher::SelfPath(), {"--gtest_list_tests", "--gtest_filter=ProcessLauncherTest.*"},
                                           file.u8string(), error);
    ASSERT_NE(good, nullptr) << error;
    ASSERT_TRUE(wait(*good));
    EXPECT_EQ(good->Code(), 0);
    EXPECT_NE(good->Output().find("AJobSaysWhenItEndedAndWhatItWrote"), std::string::npos);
    EXPECT_EQ(good->Errors(), "");
    EXPECT_EQ(ProcessLauncher::Run("no such program", {}, file.u8string(), error), nullptr);
    EXPECT_NE(error.find("no such program"), std::string::npos);
}
