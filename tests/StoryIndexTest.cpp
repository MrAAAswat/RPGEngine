// StoryRef: how a place in the content is written, and where it is.
#include "ResourcePaths.hpp"
#include "StoryRef.hpp"
#include "TestHelpers.hpp"

#include <fstream>
#include <nlohmann/json.hpp>

TEST(StoryIndexTest, RefsRoundTrip) {
    for (const std::string text : {"npc:101#/then/0/set_flag", "trigger:first_clue", "data:case.json#/proof/1",
                                   "map:StartLab#/4/3", "dialogue:a~1b#/nodes/x~0y"}) {
        const auto ref = StoryRef::Parse(text);
        ASSERT_TRUE(ref) << text;
        EXPECT_EQ(ref->Text(), text);
    }
    const auto ref = StoryRef::Parse("npc:101#/then/0");
    EXPECT_EQ(ref->kind, "npc");
    EXPECT_EQ(ref->id, "101");
    EXPECT_EQ(ref->pointer, "/then/0");
    EXPECT_EQ(StoryRef({"npc", "101", ""}).Child("then").Child(size_t{2}).Child("a/b~c").Text(), "npc:101#/then/2/a~1b~0c");
    for (const std::string bad : {"", "npc", ":101", "npc:", "npc:101#", "npc:101#then", "NPC:101"})
        EXPECT_FALSE(StoryRef::Parse(bad)) << bad;
}

TEST_F(GameDataTest, RefsResolveToFileAndPointer) {
    const std::string root = ResourcePaths::Root();
    std::ifstream in(root + "/data/npcs.json");
    const auto npcs = nlohmann::json::parse(in);

    const auto place = StoryRef{"npc", "101", "/then/0"}.Resolve(root);
    ASSERT_TRUE(place);
    EXPECT_EQ(place->file, "data/npcs.json");
    const auto& found = npcs.at(nlohmann::json::json_pointer(place->pointer));
    EXPECT_EQ(found, npcs.at(nlohmann::json::json_pointer(place->pointer.substr(0, place->pointer.find("/then")))).at("then")[0]);
    EXPECT_TRUE(found.contains("if"));   // NPC 101's then[0] is an "if" effect

    const auto trigger = StoryRef{"trigger", "first_clue", "/if"}.Resolve(root);
    ASSERT_TRUE(trigger);
    EXPECT_EQ(trigger->file, "data/triggers.json");
    std::ifstream tin(root + "/data/triggers.json");
    EXPECT_TRUE(nlohmann::json::parse(tin).at(nlohmann::json::json_pointer(trigger->pointer)).is_array());

    const auto caseFile = StoryRef::Parse("data:case.json#/proof/1")->Resolve(root);
    ASSERT_TRUE(caseFile);
    EXPECT_EQ(caseFile->file, "data/case.json");
    EXPECT_EQ(caseFile->pointer, "/proof/1");
    EXPECT_EQ(StoryRef({"map", "StartLab", "/4/3"}).Resolve(root)->file, "maps/StartLab_props.csv");

    std::ifstream sin(root + "/data/story.json");
    const auto story = nlohmann::json::parse(sin);
    const auto solved = StoryRef::Parse("situation:solved#/when/0")->Resolve(root);
    ASSERT_TRUE(solved);
    EXPECT_EQ(solved->file, "data/story.json");
    EXPECT_EQ(story.at(nlohmann::json::json_pointer(solved->pointer)), nlohmann::json::parse(R"({"case_outcome": "solved"})"));
    EXPECT_EQ(StoryRef({"quest", "the_finals", "/title"}).Resolve(root)->pointer, "/quests/0/title");

    EXPECT_FALSE(StoryRef({"npc", "99999", ""}).Resolve(root));
    EXPECT_FALSE(StoryRef({"spell", "x", ""}).Resolve(root));
}
