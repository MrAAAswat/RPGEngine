// NpcEditor: new people for npcs.json, free ids, and what an entry gets wrong.
#include "MapFixture.hpp"
#include "NpcEditor.hpp"

#include <gtest/gtest.h>

#include <set>

using nlohmann::json;
using nlohmann::ordered_json;

TEST(NpcEditorTest, NewPersonGetsAFreeIdOutsideOtherKinds) {
    Fixture f;   // NPCs 103-105, props 7, 8, 990, 999, item 300
    std::vector<std::string> errors;
    EXPECT_EQ(NpcEditor::FreeId(MapCatalog::Load(f.Root(), errors)), 100);
    // A prop or an item with an id in 100-199 takes it too; then 1000 and up.
    std::string props = R"({"props": [)";
    for (int id = 100; id <= 199; ++id) props += (id > 100 ? "," : "") + std::string(R"({"id": )") + std::to_string(id) + "}";
    f.Data("props.json", props + "]}");
    f.Data("npcs.json", R"({"npcs": [{"id": 1000, "texture": "Chief"}]})");
    EXPECT_EQ(NpcEditor::FreeId(MapCatalog::Load(f.Root(), errors)), 1001);

    // The form's entry: what the game reads, and no id until it is placed.
    PersonForm form;
    form.name = "Janitor";
    form.texture = "Chief";
    form.lines = {"Mind the floor."};
    const ordered_json entry = NpcEditor::NewEntry(form);
    EXPECT_FALSE(entry.contains("id"));
    EXPECT_EQ(entry["dialogue"][0]["lines"][0], "Mind the floor.");
    EXPECT_EQ(entry["movement"]["type"], "STILL");
    EXPECT_EQ(NpcEditor::WithId(entry, 1001).begin().key(), "id");
    const MapCatalog catalog = MapCatalog::Load(f.Root(), errors);
    EXPECT_EQ(NpcEditor::Problem(form, catalog, {"Chief"}), "");
    EXPECT_EQ(NpcEditor::Problem(form, catalog, {"Grant"}), "there is no picture npcs/Chief_Down.png");
    form.name = " ";
    EXPECT_EQ(NpcEditor::Problem(form, catalog, {"Chief"}), "give the person a name");
}

TEST(NpcEditorTest, LikeThisCopiesEverythingButIdAndName) {
    const ordered_json chief = ordered_json::parse(R"({"id": 119, "name": "The Chief", "texture": "Chief", "facing": "Left",
        "dialogue": [{"lines": ["Sit."]}], "then": [{"set_flag": "met_chief"}], "visibleIf": [{"flag": "x"}]})");
    const ordered_json copy = NpcEditor::LikeThis(chief, "The Deputy");
    EXPECT_FALSE(copy.contains("id"));
    EXPECT_EQ(copy["name"], "The Deputy");
    for (const char* field : {"texture", "facing", "dialogue", "then", "visibleIf"}) EXPECT_EQ(copy[field], chief[field]) << field;
    EXPECT_EQ(copy.size(), chief.size() - 1);
    EXPECT_FALSE(NpcEditor::LikeThis(chief, "").contains("name"));
}

TEST(NpcEditorTest, WarnsAboutAFlagOnInteractWithoutSight) {
    const auto all = [](const std::string&) { return true; };
    const auto warnings = NpcEditor::Warnings(json::parse(R"({"id": 101, "texture": "TA0", "flagOnInteract": "met_ta1"})"), all);
    ASSERT_EQ(warnings.size(), 1u);
    EXPECT_NE(warnings[0].find("flagOnInteract \"met_ta1\" is never set"), std::string::npos) << warnings[0];
    EXPECT_TRUE(NpcEditor::Warnings(json::parse(R"({"id": 111, "texture": "TA0", "sightRange": 4, "flagOnInteract": "seen"})"), all).empty());
}

TEST(NpcEditorTest, WarnsAboutUnknownFields) {
    const auto all = [](const std::string&) { return true; };
    auto warnings = NpcEditor::Warnings(json::parse(R"({"id": 114, "name": "x", "texture": "Grunt", "flags": ["a"], "colour": 3})"), all);
    ASSERT_EQ(warnings.size(), 1u);
    EXPECT_EQ(warnings[0], "the game doesn't read: colour, flags");
    // And a walker without the pictures to walk in.
    const std::set<std::string> files = {"npcs/Clerk_Down.png", "npcs/Clerk_Up.png"};
    const auto some = [&files](const std::string& file) { return files.count(file) > 0; };
    warnings = NpcEditor::Warnings(json::parse(R"({"id": 142, "texture": "Clerk", "movement": {"type": "WANDER"}})"), some);
    ASSERT_EQ(warnings.size(), 1u);
    EXPECT_EQ(warnings[0].rfind("missing walk directions: Left, Right", 0), 0u) << warnings[0];
    warnings = NpcEditor::Warnings(json::parse(R"({"id": 142, "texture": "Clerk", "facing": "Left"})"), some);
    ASSERT_EQ(warnings.size(), 1u);
    EXPECT_EQ(warnings[0].rfind("no picture facing Left", 0), 0u) << warnings[0];
    EXPECT_TRUE(NpcEditor::Warnings(json::parse(R"({"id": 142, "texture": "Clerk", "facing": "Up"})"), some).empty());
}

TEST(NpcEditorTest, MovementKeepsWhatItDoesntChange) {
    const ordered_json still = ordered_json::parse(R"({"type": "STILL", "moveInterval": 0.0, "wanderRadius": 0, "patrolPoints": [], "facing": "Left"})");
    NpcEditor::Movement m = NpcEditor::MovementOf(still);
    EXPECT_EQ(m.type, "STILL");
    EXPECT_EQ(m.radius, 0);
    EXPECT_EQ(NpcEditor::FromMovement(m, still), still);   // as it was, 0.0 and all
    m.type = "PATROL";
    m.points = {{18, 15}, {18, 19}};
    const ordered_json patrol = NpcEditor::FromMovement(m, still);
    EXPECT_EQ(patrol.dump(), R"({"type":"PATROL","moveInterval":0.0,"wanderRadius":0,"patrolPoints":[{"x":18,"y":15},{"x":18,"y":19}],"facing":"Left"})");
    // None at all: the game's defaults, and only what changed is written.
    NpcEditor::Movement none = NpcEditor::MovementOf(nullptr);
    EXPECT_EQ(none.radius, 3);
    EXPECT_FLOAT_EQ(none.interval, 2.0f);
    none.type = "WANDER";
    EXPECT_EQ(NpcEditor::FromMovement(none, nullptr), ordered_json::parse(R"({"type": "WANDER"})"));
    EXPECT_EQ(NpcEditor::MovementTypes().size(), 4u);
}

TEST(NpcEditorTest, AConversationCantReplaceTypedLines) {
    const char* why = "Take the lines away first: a conversation would replace them.";
    const auto blocked = [](const char* dialogue) { return NpcEditor::ConversationBlocked(ordered_json::parse(dialogue)); };
    EXPECT_EQ(blocked(R"([{"lines": ["Mind the floor."]}])"), why);
    // Any entry, whatever its conditions, and a line written as one text.
    EXPECT_EQ(blocked(R"([{"if": [{"flag": "x"}], "lines": []}, {"lines": ["Sit."]}])"), why);
    EXPECT_EQ(blocked(R"([{"lines": "Sit."}])"), why);
    // Nothing typed: nothing to lose.
    EXPECT_EQ(NpcEditor::ConversationBlocked(ordered_json()), "");
    EXPECT_EQ(blocked("[]"), "");
    EXPECT_EQ(blocked(R"([{"lines": []}, {"lines": [""]}, {"if": []}])"), "");
}

TEST(NpcEditorTest, OnlyWhatIsAlwaysSaidCanBecomeAQuestion) {
    const auto blocked = [](const char* dialogue) { return NpcEditor::ChoiceBlocked(ordered_json::parse(dialogue)); };
    EXPECT_EQ(blocked(R"([{"lines": ["Tea?"]}])"), "");
    EXPECT_EQ(blocked(R"([{"if": [], "lines": ["", "Tea?"]}])"), "");   // no condition is always
    const char* nothing = "Write what they say first: it becomes the question.";
    for (const char* none : {"null", "[]", R"([{"lines": []}])", R"([{"lines": [""]}])", "[7]"}) EXPECT_EQ(blocked(none), nothing) << none;
    const char* moments = "They say other things at other moments, which would be lost. It works for somebody who always says the same.";
    EXPECT_EQ(blocked(R"([{"if": [{"flag": "x"}], "lines": ["Tea?"]}])"), moments);
    EXPECT_EQ(blocked(R"([{"if": [{"flag": "x"}], "lines": ["Tea?"]}, {"lines": ["Coffee?"]}])"), moments);
    EXPECT_EQ(blocked(R"([{"lines": ["Tea?"]}, {"lines": ["Coffee?"]}])"), moments);
}

TEST(NpcEditorTest, LinesBelowWhatIsAlwaysSaidAreNeverSaid) {
    const auto said = ordered_json::parse(R"([{"if": [{"flag": "x"}], "lines": ["A"]}, {"if": [], "lines": ["B"]}, {"if": [{"flag": "y"}], "lines": ["C"]}, {"lines": ["D"]}])");
    EXPECT_FALSE(NpcEditor::NeverSaid(said, 0));
    EXPECT_FALSE(NpcEditor::NeverSaid(said, 1));
    EXPECT_TRUE(NpcEditor::NeverSaid(said, 2));
    EXPECT_TRUE(NpcEditor::NeverSaid(said, 3));
    // What the game leaves out isn't said, so what is below it is.
    EXPECT_FALSE(NpcEditor::NeverSaid(ordered_json::parse(R"([7, {"lines": "A"}, {"lines": ["B"]}])"), 2));
}

// The checks name a value of the wrong type; what the editor says about the person goes on without it.
TEST(NpcEditorTest, ValuesOfTheWrongTypeAreReadAsMissing) {
    const auto all = [](const std::string&) { return true; };
    const json entry = json::parse(R"({"id": 101, "name": 5, "texture": 7, "facing": 1, "visible": "no", "movement": {"type": 3},
                                       "sightRange": "x", "sightDirection": 2, "flagOnInteract": 4, "dialogue": [7]})");
    EXPECT_EQ(NpcEditor::Warnings(entry, all).size(), 1u);   // the flag nobody sets
    using Lines = std::vector<std::pair<std::string, std::string>>;
    EXPECT_EQ(NpcEditor::Summary(entry), (Lines{{"name", ""}, {"looks like", "?, facing Down"}, {"moves", "stands still"}}));
    json watching = json::parse(R"({"id": 101, "texture": "TA0", "sightRange": 3, "sightDirection": 2, "flagOnInteract": 4})");
    EXPECT_EQ(NpcEditor::Summary(watching).back().second, "3 cells Down, then walks up and sets ");
    watching["sightDirection"] = "";   // the game takes it for Down
    EXPECT_EQ(NpcEditor::Summary(watching).back().second, "3 cells Down, then walks up and sets ");
}
