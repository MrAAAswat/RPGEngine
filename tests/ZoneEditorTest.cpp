// The rules of the map editor's Zones tool (ZoneEditor): what a press on a zone
// holds, and zones.json (and triggers.json, for a rename) after each change, with
// every other byte as it was.
#include "ZoneEditor.hpp"

#include <gtest/gtest.h>

#include <tuple>

namespace {

const std::string ZONES = "{\r\n"
                          "  \"$schema\": \"../schemas/zones.schema.json\",\r\n"
                          "  \"zones\": [\r\n"
                          "    { \"id\": \"back_of_the_class\", \"map\": \"Class12F\", \"x\": 0, \"y\": 2, \"w\": 3, \"h\": 3 }\r\n"
                          "  ]\r\n"
                          "}\r\n";

const std::string TRIGGERS = R"({
  "triggers": [
    {
      "id": "ink_on_the_floor",
      "on": "ZoneEntered",
      "zone": "back_of_the_class",
      "once": true,
      "then": [{"say": "Red drops on the floor."}]
    },
    {
      "id": "a_note",
      "on": "ClueAdded",
      "clue": "back_of_the_class",
      "then": [{"say": "The back of the class."}]
    }
  ]
}
)";

Zone Make(const std::string& id, int x, int y, int w, int h, const std::string& map = "Class12F") {
    Zone z;
    z.id = id;
    z.map = map;
    z.x = x;
    z.y = y;
    z.w = w;
    z.h = h;
    return z;
}

}  // namespace

TEST(ZoneEditorTest, DrawingWritesOneLine) {
    const auto e = ZoneEditor::Add(ZONES, Make("by_the_door", 17, 1, 2, 3), 20, 12);
    ASSERT_EQ(e.error, "");
    EXPECT_EQ(e.zones, "{\r\n"
                       "  \"$schema\": \"../schemas/zones.schema.json\",\r\n"
                       "  \"zones\": [\r\n"
                       "    { \"id\": \"back_of_the_class\", \"map\": \"Class12F\", \"x\": 0, \"y\": 2, \"w\": 3, \"h\": 3 },\r\n"
                       "    { \"id\": \"by_the_door\", \"map\": \"Class12F\", \"x\": 17, \"y\": 1, \"w\": 2, \"h\": 3 }\r\n"
                       "  ]\r\n"
                       "}\r\n");
    EXPECT_EQ(e.triggers, "");
    EXPECT_EQ(e.what, "made the zone \"by_the_door\": 2x3 at 17,1 of Class12F");
    // A game's first zone makes the file, in the same style.
    const auto first = ZoneEditor::Add("", Make("zone", 1, 1, 1, 1, "R"), 6, 3, "../schemas/zones.schema.json");
    EXPECT_EQ(first.zones, "{\n  \"$schema\": \"../schemas/zones.schema.json\",\n  \"zones\": [\n"
                           "    { \"id\": \"zone\", \"map\": \"R\", \"x\": 1, \"y\": 1, \"w\": 1, \"h\": 1 }\n  ]\n}\n");
    EXPECT_EQ(ZoneEditor::ZonesIn(first.zones).size(), 1u);
    // The id is new: the next free one, and one already used is refused.
    EXPECT_EQ(ZoneEditor::FreeId(ZoneEditor::ZonesIn(ZONES)), "zone");
    EXPECT_EQ(ZoneEditor::FreeId({Make("zone", 0, 0, 1, 1), Make("zone_2", 0, 0, 1, 1)}), "zone_3");
    EXPECT_NE(ZoneEditor::Add(ZONES, Make("back_of_the_class", 5, 5, 1, 1), 20, 12).error.find("called that already"),
              std::string::npos);
}

TEST(ZoneEditorTest, ResizeKeepsId) {
    const auto e = ZoneEditor::Change(ZONES, "back_of_the_class", Make("ignored", 0, 2, 4, 3), 20, 12);
    ASSERT_EQ(e.error, "");
    EXPECT_NE(e.zones.find("{ \"id\": \"back_of_the_class\", \"map\": \"Class12F\", \"x\": 0, \"y\": 2, \"w\": 4, \"h\": 3 }"),
              std::string::npos)
        << e.zones;
    EXPECT_EQ(e.what, "resized the zone \"back_of_the_class\": 4x3 at 0,2 of Class12F");
    EXPECT_EQ(ZoneEditor::Change(ZONES, "back_of_the_class", Make("", 1, 3, 3, 3), 20, 12).what,
              "moved the zone \"back_of_the_class\": 3x3 at 1,3 of Class12F");
    // Nothing to change: no text, no error.
    const auto same = ZoneEditor::Change(ZONES, "back_of_the_class", Make("", 0, 2, 3, 3), 20, 12);
    EXPECT_EQ(same.zones, "");
    EXPECT_EQ(same.error, "");
    // A zone that leaves w and h out (1 each) keeps leaving them out while they stay 1.
    const std::string small = R"({"zones": [{"id": "spot", "map": "R", "x": 1, "y": 1}]})";
    EXPECT_EQ(ZoneEditor::Change(small, "spot", Make("", 2, 1, 1, 1, "R"), 6, 3).zones,
              R"({"zones": [{"id": "spot", "map": "R", "x": 2, "y": 1}]})");
    EXPECT_NE(ZoneEditor::Change(ZONES, "gone", Make("", 0, 0, 1, 1), 20, 12).error.find("no zone \"gone\""), std::string::npos);
}

TEST(ZoneEditorTest, RenamingChangesTheTriggersWaitingForIt) {
    const auto e = ZoneEditor::Rename(ZONES, TRIGGERS, "back_of_the_class", "ink_corner");
    ASSERT_EQ(e.error, "");
    EXPECT_NE(e.zones.find("{ \"id\": \"ink_corner\", \"map\": \"Class12F\""), std::string::npos) << e.zones;
    // The trigger waiting for it waits for the new name; a clue of the same name is left alone.
    std::string expected = TRIGGERS;
    expected.replace(expected.find("\"zone\": \"back_of_the_class\""), 27, "\"zone\": \"ink_corner\"");
    EXPECT_EQ(e.triggers, expected);
    EXPECT_EQ(e.what, "renamed the zone \"back_of_the_class\" \"ink_corner\", and in the 1 trigger waiting for it: ink_on_the_floor");
    EXPECT_EQ(ZoneEditor::UsedByText(ZoneEditor::UsedBy(nlohmann::json::parse(TRIGGERS), "back_of_the_class")),
              "used by 1 trigger: ink_on_the_floor");
    EXPECT_EQ(ZoneEditor::UsedByText({}), "no trigger waits for it yet");
    // Names a zone can't have, or another zone has.
    for (const char* bad : {"", "two words", "back-of-the-class"})
        EXPECT_NE(ZoneEditor::Rename(ZONES, TRIGGERS, "back_of_the_class", bad).error, "") << bad;
    const std::string two = R"({"zones": [{"id": "a", "map": "R", "x": 0, "y": 0}, {"id": "b", "map": "R", "x": 1, "y": 0}]})";
    EXPECT_EQ(ZoneEditor::Rename(two, "", "a", "b").error, "the zone \"b\" of R is called that already");
    const auto noTriggers = ZoneEditor::Rename(two, "", "a", "c");   // a game without triggers.json
    EXPECT_EQ(noTriggers.error, "");
    EXPECT_EQ(noTriggers.triggers, "");
}

TEST(ZoneEditorTest, ZoneOutsideMapRefused) {
    EXPECT_EQ(ZoneEditor::Add(ZONES, Make("far", 18, 10, 3, 3), 20, 12).error, "it would reach outside Class12F (20x12)");
    EXPECT_EQ(ZoneEditor::Add(ZONES, Make("left", -1, 0, 2, 2), 20, 12).error, "it would reach outside Class12F (20x12)");
    EXPECT_EQ(ZoneEditor::Change(ZONES, "back_of_the_class", Make("", 0, 10, 3, 3), 20, 12).error,
              "it would reach outside Class12F (20x12)");
    EXPECT_EQ(ZoneEditor::Add(ZONES, Make("flat", 1, 1, 0, 2), 20, 12).error, "a zone is at least one cell");
}

TEST(ZoneEditorTest, APressHoldsAnEdgeACornerOrTheWholeZone) {
    using G = ZoneEditor::Grip;
    const Zone z = Make("z", 2, 2, 3, 3);   // cells 2..4: its edges are at 2 and 5
    EXPECT_EQ(ZoneEditor::GripAt(z, {3.5f, 3.5f}), G::MOVE);
    EXPECT_EQ(ZoneEditor::GripAt(z, {2.1f, 3.5f}), G::LEFT);
    EXPECT_EQ(ZoneEditor::GripAt(z, {1.8f, 3.5f}), G::LEFT);   // a little outside still holds it
    EXPECT_EQ(ZoneEditor::GripAt(z, {4.9f, 4.9f}), G::RIGHT | G::BOTTOM);
    EXPECT_EQ(ZoneEditor::GripAt(z, {3.5f, 2.2f}), G::TOP);
    EXPECT_EQ(ZoneEditor::GripAt(z, {1.0f, 3.5f}), G::NONE);
    EXPECT_EQ(ZoneEditor::GripAt(Make("one", 0, 0, 1, 1), {0.5f, 0.5f}), G::MOVE);   // a cell's middle moves it
    EXPECT_EQ(ZoneEditor::GripAt(Make("one", 0, 0, 1, 1), {0.9f, 0.5f}), G::RIGHT);
    // Dragging: by whole cells; an edge stops a cell before the opposite one.
    const Zone moved = ZoneEditor::Dragged(z, G::MOVE, {3.5f, 3.5f}, {5.4f, 2.6f});
    EXPECT_EQ(std::tie(moved.x, moved.y, moved.w, moved.h), std::make_tuple(4, 1, 3, 3));
    const Zone wider = ZoneEditor::Dragged(z, G::RIGHT, {5.0f, 3.0f}, {7.2f, 9.0f});
    EXPECT_EQ(std::tie(wider.x, wider.y, wider.w, wider.h), std::make_tuple(2, 2, 5, 3));
    const Zone thin = ZoneEditor::Dragged(z, G::LEFT | G::TOP, {2.0f, 2.0f}, {9.0f, 9.0f});
    EXPECT_EQ(std::tie(thin.x, thin.y, thin.w, thin.h), std::make_tuple(4, 4, 1, 1));
    const Zone spanned = ZoneEditor::Spanning("s", "R", {5, 1}, {2, 3});
    EXPECT_EQ(std::tie(spanned.x, spanned.y, spanned.w, spanned.h), std::make_tuple(2, 1, 4, 3));
    // The smallest zone holding a cell is the one a click means.
    const std::vector<Zone> zones = {Make("big", 0, 0, 6, 6), Make("small", 1, 1, 2, 2), Make("other", 1, 1, 1, 1, "X")};
    EXPECT_EQ(ZoneEditor::At(zones, "Class12F", {1, 1})->id, "small");
    EXPECT_EQ(ZoneEditor::At(zones, "Class12F", {5, 5})->id, "big");
    EXPECT_EQ(ZoneEditor::At(zones, "Class12F", {7, 7}), nullptr);
}

TEST(ZoneEditorTest, RemovingNamesTheTriggersThatWaitForIt) {
    const auto e = ZoneEditor::Remove(ZONES, TRIGGERS, "back_of_the_class");
    ASSERT_EQ(e.error, "");
    EXPECT_EQ(e.zones, "{\r\n  \"$schema\": \"../schemas/zones.schema.json\",\r\n  \"zones\": [\r\n  ]\r\n}\r\n");
    EXPECT_EQ(e.triggers, "");   // left as they are; --check names them
    EXPECT_EQ(e.what, "took away the zone \"back_of_the_class\"; 1 trigger in triggers.json still waits for it and won't fire "
                      "now: ink_on_the_floor");
}

// An entry the game leaves out (its id isn't text) doesn't stop the others from being edited.
TEST(ZoneEditorTest, EntriesWithValuesOfTheWrongTypeAreLeftAlone) {
    const std::string zones = R"({"zones": [{"id": 5, "map": "R", "x": 0, "y": 0}, {"id": "a", "map": "R", "x": 1, "y": 1}]})";
    const std::string triggers = R"({"triggers": [{"id": "t", "on": 7, "zone": "a"}, {"id": "u", "on": "ZoneEntered", "zone": "a"}]})";
    EXPECT_EQ(ZoneEditor::UsedBy(nlohmann::json::parse(triggers), "a"), (std::vector<std::string>{"t", "u"}));
    const auto moved = ZoneEditor::Change(zones, "a", Make("a", 2, 1, 1, 1, "R"), 5, 5);
    EXPECT_EQ(moved.error, "");
    EXPECT_EQ(moved.zones, R"({"zones": [{"id": 5, "map": "R", "x": 0, "y": 0}, {"id": "a", "map": "R", "x": 2, "y": 1}]})");
    const auto renamed = ZoneEditor::Rename(zones, triggers, "a", "b");
    EXPECT_EQ(renamed.error, "");
    EXPECT_EQ(renamed.zones, R"({"zones": [{"id": 5, "map": "R", "x": 0, "y": 0}, {"id": "b", "map": "R", "x": 1, "y": 1}]})");
    EXPECT_EQ(renamed.triggers, R"({"triggers": [{"id": "t", "on": 7, "zone": "b"}, {"id": "u", "on": "ZoneEntered", "zone": "b"}]})");
}

// A zone the game leaves out still has its name, and a trigger may name one under a misspelled field.
TEST(ZoneEditorTest, ABrokenEntryThatNamesItStopsTheChange) {
    const std::string zones = R"({"zones": [{"id": "b", "map": "R", "x": "0", "y": 0}, {"id": "a", "map": "R", "x": 1, "y": 1}]})";
    const std::string broken = "zones.json: zone \"b\" is broken and still has that name; mend it first";
    EXPECT_EQ(ZoneEditor::Rename(zones, "", "a", "b").error, broken);
    EXPECT_EQ(ZoneEditor::Add(zones, Make("b", 2, 2, 1, 1, "R"), 5, 5).error, broken);
    EXPECT_EQ(ZoneEditor::Rename(zones, "", "a", "c").error, "");
    const std::string twice = R"({"zones": [{"id": "a", "map": "R", "x": "0", "y": 0}, {"id": "a", "map": "R", "x": 1, "y": 1}]})";
    for (const auto& e : {ZoneEditor::Rename(twice, "", "a", "c"), ZoneEditor::Change(twice, "a", Make("a", 2, 1, 1, 1, "R"), 5, 5),
                          ZoneEditor::Remove(twice, "", "a")})
        EXPECT_EQ(e.error, "zones.json: zone \"a\" is broken and still has that name; mend it first");

    const std::string one = R"({"zones": [{"id": "a", "map": "R", "x": 1, "y": 1}]})";
    const auto trigger = [](const std::string& field) {
        return R"({"triggers": [{"id": "t", "on": "ZoneEntered", ")" + field + R"(": "a", "then": []}]})";
    };
    EXPECT_EQ(ZoneEditor::Rename(one, trigger("zoen"), "a", "c").error, "triggers.json: trigger \"t\" is broken and still names \"a\"; mend it first");
    EXPECT_EQ(ZoneEditor::Rename(one, trigger("map"), "a", "c").error, "");   // a map of the same name
    EXPECT_EQ(ZoneEditor::Rename(one, trigger("zoen"), "a", "a").error, "");
}
