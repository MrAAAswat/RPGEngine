// What the story view shows, without a window: a selected block or thing and
// where it is used, badges from what can be reached, and where a use is
// written (for "Open in VS Code").
#include "ContentTools.hpp"
#include "GameFlags.hpp"
#include "JsonEdit.hpp"
#include "ResourcePaths.hpp"
#include "StoryViewerModel.hpp"
#include "TestHelpers.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <fstream>
#include <sstream>

using json = nlohmann::json;
using Ids = std::vector<std::string>;

namespace {

std::string ReadText(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    std::ostringstream s;
    s << in.rdbuf();
    return s.str();
}

bool HasUse(const StoryViewerModel::Details& d, const std::string& verb, const std::string& where) {
    return std::any_of(d.uses.begin(), d.uses.end(),
                       [&](const StoryViewerModel::Use& u) { return u.verb == verb && u.where.Text() == where; });
}

}  // namespace

TEST(StoryViewerModelTest, SelectingAThingShowsWhereItIsUsed) {
    InitDatabasesOnce();
    const ContentTools::GameRuleSet game;
    StoryViewerModel model;
    model.Load(game, ResourcePaths::Root());
    EXPECT_FALSE(model.Derived());

    ASSERT_TRUE(model.Select("flag:questioned_professor"));
    const auto flag = model.Describe(model.Selected());
    EXPECT_FALSE(flag.block);   // not a block of the situation view, but its uses are shown
    EXPECT_FALSE(flag.about.empty());   // the registry's words
    EXPECT_TRUE(HasUse(flag, "read by", "situation:professor_questioned#/when/0/flag"));
    EXPECT_TRUE(HasUse(flag, "read by", "data:case.json#/suspects/3/if/0/flag"));
    EXPECT_TRUE(std::any_of(flag.uses.begin(), flag.uses.end(), [](const StoryViewerModel::Use& u) {
        return u.verb == "set by" && u.where.kind == "dialogue" && u.where.id == "professor";
    }));
    EXPECT_EQ(std::count(flag.things.begin(), flag.things.end(), "situation:professor_questioned"), 1);

    ASSERT_TRUE(model.Select("seal_explained"));   // a block's name alone
    EXPECT_EQ(model.Selected(), "situation:seal_explained");
    const auto seal = model.Describe(model.Selected());
    EXPECT_TRUE(seal.block);
    EXPECT_EQ(seal.lane, "The Finals");
    EXPECT_EQ(seal.before, (Ids{"situation:folder_examined", "situation:clerk_questioned"}));
    EXPECT_EQ(seal.after, (Ids{"situation:ready_to_accuse"}));
    EXPECT_EQ(seal.when, (Ids{"has_clue sealed_by_professor"}));
    EXPECT_NE(std::find(seal.things.begin(), seal.things.end(), "clue:sealed_by_professor"), seal.things.end());
    EXPECT_EQ(seal.where.Text(), "situation:seal_explained");
    EXPECT_TRUE(HasUse(seal, "read by", "situation:ready_to_accuse#/after/0"));
    EXPECT_FALSE(HasUse(seal, "set by", "situation:seal_explained"));   // its own entry: "Open in VS Code" 
    EXPECT_EQ(seal.badge, "");

    EXPECT_FALSE(model.Select("no_such_thing"));
    EXPECT_EQ(model.Selected(), "situation:seal_explained");   // unchanged
    // In an id, a title or an about, any case: "the seal and the ink as proof" is "solved"'s.
    EXPECT_EQ(model.Matching("SEAL"), (Ids{"situation:folder_examined", "situation:seal_explained", "situation:solved"}));
}

TEST(StoryViewerModelTest, BadgesComeFromWhatCanBeReached) {
    InitDatabasesOnce();
    {   // every situation of The Finals can be reached, and --check finds no problem in the outline
        const ContentTools::GameRuleSet game;
        StoryViewerModel model;
        model.Load(game, ResourcePaths::Root());
        for (const auto& n : model.Graph().nodes) EXPECT_EQ(model.Badge(n.id), "") << n.id;
        for (const auto& f : model.Findings()) EXPECT_FALSE(f.problem) << f.text;
    }
    GameFlags::Flags.clear();
    TestCharacter player;
    GameContext game{player};
    RecordingScreen screen;
    Rules rules;
    Story& story = game.AddModule(std::make_unique<Story>());
    RegisterEngineRules(rules, screen);
    RegisterStoryRules(rules, story);
    const json file = json::parse(R"({ "quests": [{ "id": "q", "main": true }],
      "situations": [ { "id": "hired", "quest": "q", "when": [{ "flag": "took_file" }] },
                      { "id": "far", "quest": "q", "when": [{ "flag": "never" }] },
                      { "id": "end", "quest": "q", "after": ["hired", "far"], "ends": true } ] })");
    std::vector<std::string> errors;
    story.ReadIds(file);
    story.Define(file, rules, errors);
    ASSERT_EQ(errors, std::vector<std::string>{});
    StoryIndex index(rules, "");
    index.Add("flag", "took_file", StoryIndex::Use::SETS, {"npc", "101", "/then/0/set_flag"}, "NPC 101");
    index.Add("flag", "lost", StoryIndex::Use::SETS, {"npc", "102", "/then/0/set_flag"}, "NPC 102", false);
    StoryReach reach;
    reach.got = {{"situation", "hired"}, {"flag", "took_file"}};
    StoryViewerModel model;
    model.Show(rules, story, index, reach, {{"story.json: situation \"far\" (main quest): can never be reached", true,
                                             StoryViewerModel::NodeIn("story.json: situation \"far\"")}});
    EXPECT_EQ(model.Badge("situation:hired"), "");
    EXPECT_EQ(model.Badge("situation:far"), "can never be reached: its \"when\" can never hold");
    EXPECT_EQ(model.Badge("situation:end"), "can never be reached: \"far\", before it, can't be");
    EXPECT_EQ(model.Badge("flag:took_file"), "");
    EXPECT_EQ(model.Badge("flag:lost"), "only people who stand on no map set it");
    EXPECT_EQ(model.Findings()[0].node, "situation:far");
    EXPECT_EQ(model.Describe("situation:end").before, (Ids{"situation:hired", "situation:far"}));

    // A flag only story.json's list names (just made, used nowhere yet) can be selected.
    const json listed = json::parse(R"({ "situations": [], "flags": { "noted": { "about": "Wrote it down" } } })");
    story.ReadIds(listed);
    story.Define(listed, rules, errors);
    model.Show(rules, story, index, reach, {});
    EXPECT_TRUE(model.Select("flag:noted"));
    EXPECT_TRUE(model.Describe("flag:noted").uses.empty());
    EXPECT_FALSE(model.Select("flag:unlisted"));
}

TEST(StoryViewerModelTest, LocatesWhereAUseIsWritten) {
    InitDatabasesOnce();
    const std::string root = ResourcePaths::Root();
    const auto spot = StoryViewerModel::Locate(root, *StoryRef::Parse("situation:solved#/when/0"));
    ASSERT_TRUE(spot);
    EXPECT_EQ(spot->file, root + "/data/story.json");
    // The '{' of the first condition of "solved"'s "when".
    const std::string text = ReadText(spot->file);
    const size_t at = text.rfind('{', text.find("\"case_outcome\": \"solved\""));
    ASSERT_NE(at, std::string::npos);
    EXPECT_EQ(spot->line, 1 + std::count(text.begin(), text.begin() + static_cast<std::ptrdiff_t>(at), '\n'));
    EXPECT_EQ(spot->col, static_cast<int>(at - text.rfind('\n', at)));

    // A map's cell: its row's line, its column's field.
    const auto cell = StoryViewerModel::Locate(root, *StoryRef::Parse("map:StartLab#/2/3"));
    ASSERT_TRUE(cell);
    EXPECT_EQ(cell->file, root + "/maps/StartLab_props.csv");
    EXPECT_EQ(cell->line, 3);
    const std::string csv = ReadText(cell->file);
    size_t line = 0;
    for (int r = 0; r < 2; ++r) line = csv.find('\n', line) + 1;
    size_t field = line;
    for (int c = 0; c < 3; ++c) field = csv.find(',', field) + 1;
    EXPECT_EQ(cell->col, static_cast<int>(field - line) + 1);

    EXPECT_FALSE(StoryViewerModel::Locate(root, *StoryRef::Parse("situation:no_such")));
    EXPECT_EQ(StoryViewerModel::VsCodeUrl({"C:/Game Files/data/story.json", 12, 5}),
              "vscode://file/C:/Game%20Files/data/story.json:12:5");
    EXPECT_EQ(StoryViewerModel::VsCodeUrl({"/home/me/data/npcs.json", 1, 1}), "vscode://file/home/me/data/npcs.json:1:1");
    EXPECT_EQ(StoryViewerModel::NodeIn("story.json: situation \"b\": after: a circle"), "situation:b");
    EXPECT_EQ(StoryViewerModel::NodeIn("npcs.json: NPC 103 then: flag \"aksed\" is not listed; situation \"x\""),
              "flag:aksed");
    EXPECT_EQ(StoryViewerModel::NodeIn("story.json: quest \"q\": none of its ends can be reached"), "");
}

TEST(JsonEditTest, LocatePointerFindsValuesAndFields) {
    const std::string text = "{\n  \"list\": [\n    { \"id\": 1, \"a/b\": [10, 20] },\n    { \"id\": 2 }\n  ]\n}\n";
    auto at = [&](const std::string& pointer) -> std::pair<int, int> {
        const auto loc = JsonEdit::LocatePointer(text, pointer);
        return loc ? std::make_pair(loc->line, loc->col) : std::make_pair(0, 0);
    };
    EXPECT_EQ(at(""), std::make_pair(1, 1));
    EXPECT_EQ(at("/list"), std::make_pair(2, 3));         // a field: where its name starts
    EXPECT_EQ(at("/list/0"), std::make_pair(3, 5));       // an element: where it starts
    EXPECT_EQ(at("/list/0/a~1b"), std::make_pair(3, 16));
    EXPECT_EQ(at("/list/0/a~1b/1"), std::make_pair(3, 28));
    EXPECT_EQ(at("/list/1/id"), std::make_pair(4, 7));
    EXPECT_EQ(at("/list/2"), std::make_pair(0, 0));       // no such element
    EXPECT_EQ(at("/nope"), std::make_pair(0, 0));
    EXPECT_FALSE(JsonEdit::LocatePointer("{ \"x\": ", "/x"));   // not valid JSON
}
