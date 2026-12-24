// The story as blocks and arrows: story.json's situations in quest lanes, or a
// view derived from the data when there is no story.json; and where the
// blocks go (StoryLayout), the same whatever order the file lists them in.
#include "ContentTools.hpp"
#include "GameFlags.hpp"
#include "StoryGraph.hpp"
#include "StoryLayout.hpp"
#include "TestHelpers.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>

using json = nlohmann::json;
using Ids = std::vector<std::string>;

namespace {

bool HasEdge(const StoryGraph& g, const std::string& from, const std::string& to) {
    return std::find(g.edges.begin(), g.edges.end(), StoryGraph::Edge{from, to}) != g.edges.end();
}

Ids LaneIds(const StoryGraph& g) {
    Ids out;
    for (const auto& l : g.lanes) out.push_back(l.id);
    return out;
}

}  // namespace

class StoryGraphTest : public GameDataTest {
protected:
    void SetUp() override {
        GameDataTest::SetUp();
        GameFlags::Flags.clear();
        RegisterEngineRules(rules, screen);
        RegisterStoryRules(rules, *story);
    }
    void TearDown() override { GameFlags::Flags.clear(); }

    void Define(const json& file) {
        std::vector<std::string> errors;
        story->ReadIds(file);
        story->Define(file, rules, errors);
        ASSERT_EQ(errors, std::vector<std::string>{});
    }

    TestCharacter player;
    GameContext game{player};
    RecordingScreen screen;
    Rules rules;
    Story* story = &game.AddModule(std::make_unique<Story>());
};

TEST_F(StoryGraphTest, FinalsHasItsSituationsInTwoQuests) {
    const ContentTools::GameRuleSet finals;
    const Story& outline = finals.Outline();
    const StoryGraph g = StoryGraph::FromStory(outline, finals.Story());
    EXPECT_FALSE(g.derived);
    ASSERT_EQ(g.nodes.size(), outline.Situations().size());
    EXPECT_GE(g.nodes.size(), 14u);
    size_t afters = 0;
    for (const auto& s : outline.Situations()) afters += s.after.size();
    EXPECT_EQ(g.edges.size(), afters);
    EXPECT_EQ(LaneIds(g), (Ids{"the_finals", "the_gang"}));   // the main quest on top
    EXPECT_TRUE(g.lanes[0].main);
    EXPECT_EQ(g.lanes[0].title, "The Finals");
    EXPECT_TRUE(HasEdge(g, "situation:folder_examined", "situation:seal_explained"));
    EXPECT_TRUE(HasEdge(g, "situation:clerk_questioned", "situation:seal_explained"));
    EXPECT_TRUE(HasEdge(g, "situation:ready_to_accuse", "situation:solved"));
    const StoryGraph::Node* solved = g.Find("situation:solved");
    ASSERT_NE(solved, nullptr);
    EXPECT_TRUE(solved->ends);
    EXPECT_EQ(solved->lane, "the_finals");
    EXPECT_EQ(g.Find("situation:gang_tip")->lane, "the_gang");
    EXPECT_EQ(g.Before("situation:seal_explained"), (Ids{"situation:folder_examined", "situation:clerk_questioned"}));
    EXPECT_EQ(g.After("situation:on_campus").size(), 8u);
}

TEST_F(StoryGraphTest, WithoutSituationsItIsDerivedFromTheData) {
    // The sample game's cook: the axe lies in the garden; the conversation
    // takes it and sets "helped".
    StoryIndex index(rules, "");
    index.Add("item", "Axe", StoryIndex::Use::SETS, {"map", "Garden", "/5/7"}, "lying on Garden (7, 5)");
    index.Walk(json::parse(R"({ "start": [ { "if": [{ "flag": "helped" }], "node": "thanks" },
                                           { "if": [{ "has_item": "Axe" }], "node": "back" } ],
                                "nodes": { "back": { "then": [{ "take_item": "Axe" }, { "set_flag": "helped" }] } } })"),
               {"dialogue", "cook", ""}, "dialogue \"cook\"");
    index.Walk(json::parse(R"({ "then": [{ "start_dialogue": "cook" }] })"), {"npc", "101", ""}, "NPC 101");
    const StoryGraph g = StoryGraph::FromStory(*story, index);   // no story.json: derived
    EXPECT_TRUE(g.derived);
    Ids nodes;
    for (const auto& n : g.nodes) nodes.push_back(n.id);
    EXPECT_EQ(nodes, (Ids{"flag:helped", "item:Axe", "dialogue:cook"}));
    EXPECT_EQ(LaneIds(g), (Ids{"flag", "item", "dialogue"}));
    EXPECT_TRUE(HasEdge(g, "item:Axe", "flag:helped"));        // read and set by the same conversation
    EXPECT_TRUE(HasEdge(g, "dialogue:cook", "flag:helped"));   // the conversation leads to what it sets
    EXPECT_EQ(g.edges.size(), 2u);                             // nothing from "helped" to itself
    // How many places set and read each: the map and the conversation's start for the axe.
    EXPECT_EQ(std::make_pair(g.Find("item:Axe")->sets, g.Find("item:Axe")->reads), std::make_pair(1, 1));
    EXPECT_EQ(std::make_pair(g.Find("flag:helped")->sets, g.Find("flag:helped")->reads), std::make_pair(1, 1));
    EXPECT_EQ(g.Find("dialogue:cook")->sets, 1);   // started by NPC 101
}

TEST_F(StoryGraphTest, LayoutColumnsFollowTheAfters) {
    const ContentTools::GameRuleSet finals;
    const StoryGraph g = StoryGraph::FromStory(finals.Outline(), finals.Story());
    const StoryLayout layout = StoryLayout::Arrange(g);
    auto column = [&](const std::string& s) { return layout.cells.at("situation:" + s).column; };
    EXPECT_EQ(layout.columns, 7);
    EXPECT_EQ(column("case_assigned"), 0);
    EXPECT_EQ(column("sent_to_ntut"), 1);
    EXPECT_EQ(column("on_campus"), 2);
    for (const char* s : {"bill_questioned", "guard_questioned", "folder_examined", "clerk_questioned",
                          "ink_on_the_desk", "professor_questioned", "not_enough", "wrong_one"})
        EXPECT_EQ(column(s), 3) << s;
    EXPECT_EQ(column("seal_explained"), 4);
    EXPECT_EQ(column("ready_to_accuse"), 5);
    EXPECT_EQ(column("solved"), 6);
    EXPECT_EQ(column("gang_tip"), 0);
    EXPECT_EQ(column("boss_confronted"), 0);
    // The gang's lane is below the case's, which is as tall as its fullest column.
    ASSERT_EQ(layout.bands.size(), 2u);
    EXPECT_EQ(layout.bands[0].lane, "the_finals");
    EXPECT_EQ(layout.bands[0].rows, 8);
    EXPECT_EQ(layout.bands[1].top, 8);
    EXPECT_GE(layout.cells.at("situation:gang_tip").row, 8);
    EXPECT_EQ(layout.rows, 10);
    // Each cell holds one block.
    std::set<std::pair<int, int>> used;
    for (const auto& [id, cell] : layout.cells) EXPECT_TRUE(used.insert({cell.column, cell.row}).second) << id;
}

TEST_F(StoryGraphTest, LayoutIsTheSameWhateverTheFileOrder) {
    const json file = json::parse(R"({
      "quests": [{ "id": "q", "main": true }, { "id": "side" }],
      "situations": [
        { "id": "start", "quest": "q" },
        { "id": "a", "quest": "q", "after": "start" }, { "id": "b", "quest": "q", "after": "start" },
        { "id": "c", "quest": "q", "after": "start" }, { "id": "d", "quest": "q", "after": ["a", "c"] },
        { "id": "e", "quest": "q", "after": "b" }, { "id": "end", "quest": "q", "after": ["d", "e"], "ends": true },
        { "id": "rumour", "quest": "side" }, { "id": "loose" }
      ] })");
    Define(file);
    StoryIndex index(rules, "");
    const StoryLayout first = StoryLayout::Arrange(StoryGraph::FromStory(*story, index));
    EXPECT_EQ(StoryLayout::Arrange(StoryGraph::FromStory(*story, index)).cells, first.cells);   // and again
    json shuffled = file;
    auto& list = shuffled["situations"];
    std::reverse(list.begin(), list.end());
    std::rotate(list.begin(), list.begin() + 3, list.end());
    Define(shuffled);
    const StoryLayout second = StoryLayout::Arrange(StoryGraph::FromStory(*story, index));
    EXPECT_EQ(second.cells, first.cells);
    EXPECT_EQ(first.columns, 4);
    EXPECT_EQ(first.cells.at("situation:end").column, 3);
    ASSERT_EQ(first.bands.size(), 3u);   // q, side, and the situation without a quest
    EXPECT_EQ(first.bands[2].lane, "");
}

TEST_F(StoryGraphTest, LayoutKeepsArrowsShortAndIgnoresCircles) {
    StoryGraph g;
    g.derived = true;
    g.lanes = {{"flag", "flag", false}};
    for (const char* id : {"a", "b", "c", "d", "x", "y"}) g.nodes.push_back({id, "flag", id, id, "flag"});
    g.edges = {{"a", "d"}, {"b", "c"},     // in id order c would sit above d and the arrows would cross
               {"x", "y"}, {"y", "x"}};    // a circle
    const StoryLayout layout = StoryLayout::Arrange(g);
    EXPECT_EQ(layout.cells.at("a").row, 0);
    EXPECT_EQ(layout.cells.at("b").row, 1);
    EXPECT_EQ(layout.cells.at("d").row, 0);
    EXPECT_EQ(layout.cells.at("c").row, 1);
    EXPECT_EQ(layout.cells.at("x").column, 0);   // followed first, so y -> x is the arrow left out
    EXPECT_EQ(layout.cells.at("y").column, 1);
    EXPECT_EQ(layout.columns, 2);
}
