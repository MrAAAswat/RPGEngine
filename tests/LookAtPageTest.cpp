// "Look at the page" of an ending: what can be ticked, the script, and a game that is over as it starts.
#include "ContentTools.hpp"
#include "LookAtPage.hpp"
#include "PlayScript.hpp"
#include "ResourcePaths.hpp"
#include "TestHelpers.hpp"

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include <filesystem>
#include <fstream>
#include <iterator>

namespace fs = std::filesystem;
using nlohmann::json;
using LookAtPage::End;

namespace {

std::string Read(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    text.erase(std::remove(text.begin(), text.end(), '\r'), text.end());   // a checkout may have CRLF
    return text;
}

// An ending with these conditions on its pages.
StoryEnding Asking(const std::vector<std::string>& conditions) {
    StoryEnding e;
    e.id = "home";
    for (const auto& c : conditions) {
        EndingPage page;
        page.whenWritten = json::parse(c);
        e.pages.push_back(page);
    }
    return e;
}

const json* Do(const PlayScript& script) {
    for (const auto& c : script.commands)
        if (c.kind == PlayCommand::Kind::DO) return &c.value;
    return nullptr;
}

}  // namespace

TEST(LookAtPageTest, WhatThePagesAskAboutCanBeTicked) {
    const auto asked = LookAtPage::AskedBy(Asking(
        {R"([{"flag": ["b", "a"]}, {"not_flag": "c"}])", R"({"any": [{"has_item": "StudentCard"}, {"not": {"has_item": {"item": "StudentCard", "count": 3}}}]})",
         R"([{"situation": "noon"}, {"flag": "a"}, {"all": [{"situation": "noon"}]}])", "null"}));
    EXPECT_EQ(asked.flags, (std::set<std::string>{"a", "b", "c"}));
    EXPECT_EQ(asked.items, (std::map<std::string, int>{{"StudentCard", 3}}));
    EXPECT_EQ(asked.others, std::vector<std::string>{"situation noon"});
}

TEST(LookAtPageTest, TheScriptSetsWhatIsTickedAndClearsTheRest) {
    InitDatabasesOnce();
    const StoryEnding home = Asking({R"([{"flag": ["a", "b"]}, {"has_item": {"item": "StudentCard", "count": 2}}, {"has_item": "Axe_Item"}])"});
    for (const End end : {End::PLAY, End::CHECK}) {
        const PlayScript script = ParsePlayScript(LookAtPage::Script(home, {{"b"}, {"StudentCard"}}, end), "page.play");
        ASSERT_TRUE(script.errors.empty()) << script.errors[0];
        EXPECT_EQ(script.commands.back().kind == PlayCommand::Kind::PLAY, end == End::PLAY);
        ASSERT_NE(Do(script), nullptr);
        EXPECT_EQ(*Do(script), json::parse(R"([{"clear_flag": "a"}, {"set_flag": "b"},
            {"if": [{"has_item": {"item": "Axe_Item", "count": 1}}], "then": [{"take_item": {"item": "Axe_Item", "count": 1}}]},
            {"give_item": {"item": "StudentCard", "count": 2}}, {"ending": "home"}])"));
        std::vector<std::string> errors;
        json steps = *Do(script);
        steps.erase(steps.size() - 1);   // (The Finals has no ending of this kind)
        ContentTools::GameRuleSet().Get().ParseEffects(steps, "do", errors);
        EXPECT_TRUE(errors.empty()) << errors[0];
    }
    EXPECT_EQ(LookAtPage::FileName("home"), "ending_home.play");
}

// tests/play/moments/look_at_page.play is this script, and then looks at the words: CI plays it.
TEST(LookAtPageTest, TheKeptScriptIsWhatTheStudioWrites) {
    InitDatabasesOnce();
    const fs::path game = fs::u8path(DEV_RESOURCE_DIR).parent_path() / "tests" / "play" / "moments";
    const std::string real = ResourcePaths::Detail::UseRoot((game / "Resources").generic_u8string());
    {
        const ContentTools::GameRuleSet rules;
        const StoryEnding* home = rules.Outline().FindEnding("home");
        ASSERT_NE(home, nullptr);
        EXPECT_EQ(LookAtPage::AskedBy(*home).flags, std::set<std::string>{"watchman_saw"});
        const std::string script = LookAtPage::Script(*home, {{"watchman_saw"}, {}}, End::CHECK);
        EXPECT_EQ(Read(game / "look_at_page.play").substr(0, script.size()), script)
            << "write the start of tests/play/moments/look_at_page.play again";
    }
    ResourcePaths::Detail::UseRoot(real);
}

// A game may be over as it starts: its other pages can't be looked at then.
TEST(LookAtPageTest, AGameThatIsOverAsItStartsIsNamed) {
    InitDatabasesOnce();
    const std::string real = ResourcePaths::Root();
    const fs::path dir = fs::temp_directory_path() / "rpgengine_over_at_start";
    fs::remove_all(dir);
    fs::create_directories(dir);
    for (const char* folder : {"data", "maps"}) fs::copy(fs::u8path(real) / folder, dir / folder, fs::copy_options::recursive);
    const auto with = [&](const std::string& triggers) {
        std::ofstream(dir / "data" / "story.json", std::ios::binary)
            << R"({"situations": [], "endings": [{"id": "gone", "title": "Gone"}, {"id": "dawn", "title": "Dawn", "goOn": true}]})";
        std::ofstream(dir / "data" / "triggers.json", std::ios::binary) << "{\"triggers\": [" << triggers << "]}";
        return LookAtPage::OverAtStart();
    };
    ResourcePaths::Detail::UseRoot(dir.generic_u8string());
    const std::string map = ContentTools::GameRuleSet().Definition().Start().map;
    const std::string here = R"({"id": "t", "on": "MapEntered", "map": ")" + map + "\", ";
    EXPECT_EQ(with(here + R"("then": [{"ending": "gone"}]})"), "gone");
    EXPECT_EQ(with(here + R"("then": [{"ending": "dawn"}, {"ending": "gone"}]})"), "gone");
    EXPECT_EQ(with(here + R"("then": [{"ending": "dawn"}]})"), "");
    EXPECT_EQ(with(here + R"("if": [{"flag": "late"}], "then": [{"ending": "gone"}]})"), "");
    EXPECT_EQ(with(R"({"id": "t", "on": "MapEntered", "map": "NTUT", "then": [{"ending": "gone"}]})"), "");
    EXPECT_EQ(with(here + R"("then": [{"set_flag": "late"}]}, {"id": "u", "on": "FlagChanged", "flag": "late", "then": [{"ending": "gone"}]})"), "gone");
    EXPECT_EQ(with(here + R"("then": [{"set_flag": "late"}]}, {"id": "u", "on": "FlagChanged", "flag": "late", "then": [{"clear_flag": "late"}, {"set_flag": "late"}]})"), "");
    EXPECT_FALSE(ContentTools::GameRuleSet().Context().Flag("late"));   // it was only tried

    const StartPosition start = ContentTools::GameRuleSet().Definition().Start();   // a zone they stand in at once
    const auto zone = [&](int x) {
        std::ofstream(dir / "data" / "zones.json", std::ios::binary)
            << R"({"zones": [{"id": "here", "map": ")" << map << "\", \"x\": " << x << ", \"y\": " << start.y << "}]}";
        return with(R"({"id": "t", "on": "ZoneEntered", "zone": "here", "then": [{"ending": "gone"}]})");
    };
    EXPECT_EQ(zone(start.x), "gone");
    EXPECT_EQ(zone(start.x + 1), "");
    ResourcePaths::Detail::UseRoot(real);
    fs::remove_all(dir);
}
