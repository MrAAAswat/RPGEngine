// StoryRef: how a place in the content is written, and where it is. The names
// an argument gives (ArgSpec::NamesIn), and the index's uses of a thing.
#include "MapFixture.hpp"
#include "ResourcePaths.hpp"
#include "StoryIndex.hpp"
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

// Where the names are is the ArgSpec's to say: the story report, the search
// and what can be reached all ask it.
TEST(StoryIndexTest, NamesInFollowsTheArgumentsShape) {
    using A = ArgSpec;
    using Names = std::vector<std::string>;
    using json = nlohmann::json;
    const auto names = [](const A& spec, const char* arg, const std::string& topic) { return spec.NamesIn(json::parse(arg), topic); };
    EXPECT_EQ(names(A::Name("flag"), R"("a")", "flag"), Names{"a"});
    EXPECT_EQ(names(A::Names("flag"), R"("a")", "flag"), Names{"a"});
    EXPECT_EQ(names(A::Names("flag"), R"(["a", "b"])", "flag"), (Names{"a", "b"}));
    EXPECT_EQ(names(A::Item(), R"("x")", "item"), Names{"x"});
    EXPECT_EQ(names(A::Item(), R"({"item": "x", "count": 2})", "item"), Names{"x"});
    // An object's fields that take names from the topic's source, whatever their keys...
    const A handIn = A::Object({A::Name("item").Key("name"), A::Integer(1).Key("by").Optional()});
    EXPECT_EQ(names(handIn, R"({"name": "x", "by": 1})", "item"), Names{"x"});
    // ...or that are called after the topic (Lost Property's things are its items); never the others.
    const A held = A::Object({A::Name("thing").Key("item"), A::Name("person").Key("person")});
    EXPECT_EQ(names(held, R"({"item": "Umbrella", "person": "ada"})", "item"), Names{"Umbrella"});
    EXPECT_EQ(names(held, R"({"item": "Umbrella", "person": "ada"})", "person"), Names{"ada"});
    const A swap = A::Object({A::Names("item").Key("gives"), A::Item().Key("for"), A::Name("person").Key("with")});
    EXPECT_EQ(names(swap, R"({"gives": ["x", "y"], "for": {"item": "z", "count": 2}, "with": "ada"})", "item"), (Names{"x", "y", "z"}));
    // Lists of any of these.
    const A wares = A::List(A::Object({A::Name("item").Key("itemName"), A::Integer(-1).Key("quantity").Optional()}));
    EXPECT_EQ(names(wares, R"([{"itemName": "x"}, {"itemName": "y", "quantity": 1}])", "item"), (Names{"x", "y"}));
    EXPECT_EQ(names(A::List(A::Name("flag")), R"(["a", "b"])", "flag"), (Names{"a", "b"}));
    // A kind without a typed argument: a name, a list of names or an object's "item", as before.
    EXPECT_EQ(names(A(), R"({"item": "x"})", "item"), Names{"x"});
    EXPECT_EQ(names(A(), R"(["a"])", "flag"), Names{"a"});
    // What isn't a name gives none.
    EXPECT_EQ(names(handIn, R"({"name": 3})", "item"), Names{});
    EXPECT_EQ(names(handIn, R"(7)", "item"), Names{});
    EXPECT_EQ(names(handIn, R"("x")", "item"), Names{});
    EXPECT_EQ(names(A::Names("flag"), R"([1, "a"])", "flag"), Names{"a"});
}

TEST_F(GameDataTest, TheIndexFindsAThingUnderTheKindsOwnKey) {
    Fixture f;   // item 300, "Card", lies on T, where NPC 103 stands
    RecordingScreen screen;
    Rules rules;
    RegisterEngineRules(rules, screen);
    rules.AddEffect("hand_in", [](GameContext&, const nlohmann::json&, EffectResult&) {}, nullptr);
    rules.Describe("hand_in", {"hands a thing in", "{\"name\": \"Thing\", \"by\": N}", "item", KindInfo::Use::CLEARS,
                               ArgSpec::Object({ArgSpec::Name("item").Key("name"), ArgSpec::Integer(1).Key("by")})});
    f.Data("npcs.json", R"({"npcs": [{"id": 103, "texture": "Chief", "then": [{"hand_in": {"name": "Card", "by": 1}}]}]})");
    StoryIndex index(rules, "");
    index.Read(f.Root(), nullptr);
    const auto uses = index.Of("item", "Card");
    ASSERT_EQ(uses.size(), 2u);
    EXPECT_EQ(uses[0].use, StoryIndex::Use::SETS);   // lying on T
    EXPECT_EQ(uses[1].use, StoryIndex::Use::CLEARS);
    EXPECT_EQ(uses[1].where.Text(), "npc:103#/then/0/hand_in");
}
