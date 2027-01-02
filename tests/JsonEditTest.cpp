// JsonEdit: entries of a data file's list changed by id, and every other
// byte of the file left as it was.
#include "JsonEdit.hpp"

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <sstream>

namespace fs = std::filesystem;
using nlohmann::json;
using nlohmann::ordered_json;
using JsonEdit::Change;

namespace {

const std::string NPCS = R"({
  "npcs": [
    {
      "id": 101,
      "texture": "TA0",
      "dialogue": [
        {
          "lines": [
            "Hello."
          ]
        }
      ]
    },
    {
      "id": 102,
      "texture": "Chief",
      "facing": "Down"
    }
  ]
}
)";

std::string Apply(const std::string& text, const std::vector<Change>& changes) {
    std::string out, error;
    EXPECT_TRUE(JsonEdit::Apply(text, changes, out, error)) << error;
    return out;
}

std::vector<std::string> Lines(const std::string& text) {
    std::vector<std::string> lines;
    std::istringstream in(text);
    for (std::string line; std::getline(in, line);) lines.push_back(line);
    return lines;
}

std::string Read(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    std::ostringstream s;
    s << in.rdbuf();
    return s.str();
}

}  // namespace

TEST(JsonEditTest, OnlyTheChangedEntryChanges) {
    std::string expected = NPCS;
    expected.replace(expected.find("\"Down\""), 6, "\"Up\"");
    EXPECT_EQ(Apply(NPCS, {Change::Set("npcs", 102, "facing", "Up")}), expected);

    // A new field goes after the last, on a line of its own, indented as its neighbours.
    const std::string added = Apply(NPCS, {Change::Set("npcs", 102, "name", "The Chief")});
    EXPECT_NE(added.find("      \"facing\": \"Down\",\n      \"name\": \"The Chief\"\n    }"), std::string::npos) << added;
    EXPECT_EQ(added.substr(0, added.find("\"id\": 102")), NPCS.substr(0, NPCS.find("\"id\": 102")));

    // A whole entry is set field by field: the dialogue that stays keeps its text.
    ordered_json entry = ordered_json::parse(R"({"id": 101, "texture": "TA1", "dialogue": [{"lines": ["Hello."]}]})");
    std::string whole = NPCS;
    whole.replace(whole.find("\"TA0\""), 5, "\"TA1\"");
    EXPECT_EQ(Apply(NPCS, {Change::Set("npcs", 101, "", entry)}), whole);

    // Structured values keep the file's style.
    const std::string lines = Apply(NPCS, {Change::Set("npcs", 101, "dialogue", json::parse(R"([{"lines": ["Hi.", "Bye."]}])"))});
    EXPECT_NE(lines.find("      \"dialogue\": [\n        {\n          \"lines\": [\n            \"Hi.\",\n            \"Bye.\"\n"),
              std::string::npos)
        << lines;

    // Removing a field or an entry takes its comma with it.
    std::string removed = Apply(NPCS, {Change::Remove("npcs", 102, "facing")});
    EXPECT_NE(removed.find("\"texture\": \"Chief\"\n    }"), std::string::npos) << removed;
    removed = Apply(NPCS, {Change::Remove("npcs", 101)});
    EXPECT_EQ(json::parse(removed)["npcs"].size(), 1u);
    EXPECT_NE(removed.find("\"npcs\": [\n    {\n      \"id\": 102"), std::string::npos) << removed;

    // Setting what is there changes nothing.
    EXPECT_EQ(Apply(NPCS, {Change::Set("npcs", 102, "facing", "Down")}), NPCS);
}

TEST(JsonEditTest, KeepsCrlfSchemaAndComments) {
    std::string text = "{\r\n  \"$schema\": \"../schemas/props.schema.json\",\r\n  \"props\": [\r\n    {\r\n      \"id\": 89,\r\n"
                       "      \"comment\": \"PROP_PC\",\r\n      \"textures\": [\"FilingCabinet.png\"],\r\n      \"walkable\": false\r\n"
                       "    }\r\n  ]\r\n}\r\n";
    const std::string out = Apply(text, {Change::Set("props", 89, "walkable", true), Change::Set("props", 89, "zIndex", 0.8),
                                         Change::Insert("props", ordered_json::parse(R"({"id": 600, "comment": "CRATE"})")),
                                         Change::Set("props", 89, "textures", json::parse(R"(["A.png", "B.png"])"))});
    for (size_t i = out.find('\n'); i != std::string::npos; i = out.find('\n', i + 1)) ASSERT_EQ(out[i - 1], '\r') << out;
    EXPECT_EQ(out.substr(0, out.find("\"props\"")), text.substr(0, text.find("\"props\"")));
    EXPECT_NE(out.find("\"comment\": \"PROP_PC\",\r\n"), std::string::npos);
    EXPECT_NE(out.find("\"textures\": [\"A.png\", \"B.png\"],"), std::string::npos) << out;   // it was on one line
    EXPECT_NE(out.find("\"walkable\": true,\r\n      \"zIndex\": 0.8\r\n    },\r\n    {\r\n      \"id\": 600,"), std::string::npos) << out;
}

TEST(JsonEditTest, OneLineFilesStayOneLine) {
    const std::string text = "{\n  \"zones\": [\n    { \"id\": \"back\", \"map\": \"Class12F\", \"x\": 0, \"y\": 2, \"w\": 3, \"h\": 3 }\n  ]\n}\n";
    std::string out = Apply(text, {Change::Set("zones", "back", "w", 5)});
    EXPECT_EQ(out, "{\n  \"zones\": [\n    { \"id\": \"back\", \"map\": \"Class12F\", \"x\": 0, \"y\": 2, \"w\": 5, \"h\": 3 }\n  ]\n}\n");
    out = Apply(text, {Change::Insert("zones", ordered_json::parse(R"({"id": "door", "map": "Study", "x": 1, "y": 1, "w": 1, "h": 1})")),
                       Change::Set("zones", "back", "note", "for the TA")});
    const auto lines = Lines(out);
    ASSERT_EQ(lines.size(), Lines(text).size() + 1) << out;
    EXPECT_EQ(lines[2], "    { \"id\": \"back\", \"map\": \"Class12F\", \"x\": 0, \"y\": 2, \"w\": 3, \"h\": 3, \"note\": \"for the TA\" },");
    EXPECT_EQ(lines[3], "    { \"id\": \"door\", \"map\": \"Study\", \"x\": 1, \"y\": 1, \"w\": 1, \"h\": 1 }");
    // Into an empty list, and after a given entry.
    out = Apply("{\"zones\": []}", {Change::Insert("zones", ordered_json::parse(R"({"id": "a"})"))});
    EXPECT_EQ(json::parse(out)["zones"][0]["id"], "a");
    out = Apply(out, {Change::Insert("zones", ordered_json::parse(R"({"id": "c"})")), Change::Insert("zones", ordered_json::parse(R"({"id": "b"})"), "a")});
    EXPECT_EQ(json::parse(out)["zones"][1]["id"], "b");
}

TEST(JsonEditTest, RefusesAListWithANonEntry) {
    const std::string text = R"({"zones": [{"id": "a"}, 4]})";
    std::string out = "untouched", error;
    EXPECT_FALSE(JsonEdit::Apply(text, {Change::Set("zones", "a", "x", 1)}, out, error));
    EXPECT_NE(error.find("isn't an entry"), std::string::npos) << error;
    EXPECT_EQ(out, "untouched");
    EXPECT_FALSE(JsonEdit::Apply(R"({"zones": [{"id": "a"}]})", {Change::Set("zones", "b", "x", 1)}, out, error));
    EXPECT_NE(error.find("no entry with id \"b\""), std::string::npos) << error;
    EXPECT_FALSE(JsonEdit::Apply(R"({"zones": [{"id": "a"}]})", {Change::Insert("zones", ordered_json::parse(R"({"id": "a"})"))}, out, error));
    EXPECT_FALSE(JsonEdit::Apply(R"({"zones": 3})", {Change::Set("zones", "a", "x", 1)}, out, error));
    EXPECT_FALSE(JsonEdit::Apply(R"({"zones": [{"id": "a"}]})", {Change::Set("zones", "a", "id", "b")}, out, error));
    EXPECT_EQ(out, "untouched");
}

// Every entry of every list in the three games' data files: setting a field
// to what it is gives the same bytes, and changing it changes one line.
TEST(JsonEditTest, EveryRealDataFileRoundTrips) {
    const fs::path repo = fs::u8path(DEV_RESOURCE_DIR).parent_path();
    int checked = 0;
    for (const fs::path& root : {repo / "Resources", repo / "games/lost_property/Resources", repo / "games/sample/Resources"})
        for (const auto& file : fs::directory_iterator(root / "data")) {
            if (file.path().extension() != ".json") continue;
            const std::string text = Read(file.path());
            const json parsed = json::parse(text);
            for (const auto& [list, entries] : parsed.items()) {
                if (!entries.is_array() || entries.empty() || !entries[0].is_object() || !entries[0].contains("id")) continue;
                for (const auto& entry : entries)
                    for (const auto& [field, value] : entry.items()) {   // the first plain field of each entry
                        if (field == "id" || value.is_structured()) continue;
                        const std::string where = file.path().u8string() + " " + list + " " + entry["id"].dump() + " " + field;
                        EXPECT_EQ(Apply(text, {Change::Set(list, entry["id"], field, value)}), text) << where;
                        const auto before = Lines(text), after = Lines(Apply(text, {Change::Set(list, entry["id"], field, "changed")}));
                        ASSERT_EQ(before.size(), after.size()) << where;
                        int differ = 0;
                        for (size_t i = 0; i < before.size(); ++i) differ += before[i] != after[i];
                        EXPECT_EQ(differ, 1) << where;
                        ++checked;
                        break;
                    }
            }
        }
    EXPECT_GT(checked, 250);   // 297 when written
}

TEST(JsonEditTest, AddressedByIdNotIndex) {
    const std::string text = R"({"things": [{"id": "7", "n": 1}, {"id": 7, "n": 2}, {"id": 0, "n": 3}]})";
    EXPECT_EQ(json::parse(Apply(text, {Change::Set("things", 7, "n", 9)}))["things"][1]["n"], 9);
    EXPECT_EQ(json::parse(Apply(text, {Change::Set("things", "7", "n", 9)}))["things"][0]["n"], 9);
    EXPECT_EQ(json::parse(Apply(text, {Change::Set("things", 0, "n", 9)}))["things"][2]["n"], 9);
    // After an earlier change, the next one still finds its entry by id.
    const json both = json::parse(Apply(text, {Change::Remove("things", "7"), Change::Set("things", 0, "n", 5)}));
    EXPECT_EQ(both["things"].size(), 2u);
    EXPECT_EQ(both["things"][1]["n"], 5);

    const auto at = JsonEdit::Locate(NPCS, "npcs", 102, "facing");
    ASSERT_TRUE(at);
    EXPECT_EQ(at->line, 17);
    EXPECT_EQ(at->col, 7);
    EXPECT_EQ(JsonEdit::Locate(NPCS, "npcs", 101)->line, 3);
    EXPECT_FALSE(JsonEdit::Locate(NPCS, "npcs", 999));
}

TEST(JsonEditTest, PointerEditsKeepEveryOtherByte) {
    const std::string text = "{\r\n  \"flags\": {\r\n    \"a\": { \"about\": \"A\" },\r\n    \"b\": {}\r\n  },\r\n"
                             "  \"list\": [{\"if\": [{\"flag\": \"a\"}, {\"not\": {\"flag\": \"a\"}}], \"say\": \"a\"}]\r\n}\r\n";
    std::string out, error;
    ASSERT_TRUE(JsonEdit::SetMember(text, "/flags", "c", nlohmann::ordered_json{{"about", "C"}}, out, error)) << error;
    EXPECT_EQ(out, "{\r\n  \"flags\": {\r\n    \"a\": { \"about\": \"A\" },\r\n    \"b\": {},\r\n    \"c\": {\r\n"
                   "      \"about\": \"C\"\r\n    }\r\n  },\r\n"
                   "  \"list\": [{\"if\": [{\"flag\": \"a\"}, {\"not\": {\"flag\": \"a\"}}], \"say\": \"a\"}]\r\n}\r\n");
    ASSERT_TRUE(JsonEdit::SetMember(text, "/flags/b", "about", "B", out, error)) << error;
    EXPECT_NE(out.find("\"b\": { \"about\": \"B\" }\r\n"), std::string::npos) << out;
    ASSERT_TRUE(JsonEdit::RenameMember(text, "/flags", "a", "z", out, error)) << error;
    EXPECT_NE(out.find("    \"z\": { \"about\": \"A\" },\r\n"), std::string::npos) << out;
    EXPECT_FALSE(JsonEdit::RenameMember(text, "/flags", "a", "b", out, error));   // there is a "b"
    ASSERT_TRUE(JsonEdit::RemoveMember(text, "/flags", "a", out, error)) << error;
    EXPECT_EQ(out.find("\"a\": {"), std::string::npos);
    EXPECT_NE(out.find("\"flags\": {\r\n    \"b\": {}\r\n  }"), std::string::npos) << out;
    // Names inside a value: never a field's name, never outside it.
    ASSERT_TRUE(JsonEdit::ReplaceString(text, "/list/0/if", "a", "met", out, error)) << error;
    EXPECT_NE(out.find("[{\"if\": [{\"flag\": \"met\"}, {\"not\": {\"flag\": \"met\"}}], \"say\": \"a\"}]"),
              std::string::npos) << out;
    EXPECT_NE(out.find("\"a\": { \"about\": \"A\" }"), std::string::npos);
    EXPECT_FALSE(JsonEdit::ReplaceString(text, "/list/0/if", "zzz", "met", out, error));
    EXPECT_EQ(error, "no \"zzz\" at \"/list/0/if\"");
    EXPECT_FALSE(JsonEdit::SetMember(text, "/nothing", "x", 1, out, error));
}

// A new field or entry is written as the list's other entries write that field:
// on one line (spaces inside braces too) or over several.
TEST(JsonEditTest, NewValuesFollowHowTheListWritesThatField) {
    const std::string text = "{\n  \"situations\": [\n    {\n      \"id\": \"a\",\n      \"after\": [\"x\"],\n"
                             "      \"when\": [{ \"flag\": \"f\" }],\n      \"then\": [\n        { \"say\": \"hi\" }\n      ]\n"
                             "    },\n    {\n      \"id\": \"b\"\n    }\n  ]\n}\n";
    std::string out, error;
    ASSERT_TRUE(JsonEdit::Apply(text, {JsonEdit::Change::Set("situations", "b", "after", nlohmann::ordered_json::array({"a"})),
                                       JsonEdit::Change::Set("situations", "b", "when",
                                                             nlohmann::ordered_json::parse(R"([{"flag": "g"}])")),
                                       JsonEdit::Change::Set("situations", "b", "then",
                                                             nlohmann::ordered_json::parse(R"([{"say": "yo"}])"))},
                                out, error))
        << error;
    EXPECT_NE(out.find("      \"id\": \"b\",\n      \"after\": [\"a\"],\n      \"when\": [{ \"flag\": \"g\" }],\n"
                       "      \"then\": [\n        {\n          \"say\": \"yo\"\n        }\n      ]\n"),
              std::string::npos)
        << out;
    const auto entry = nlohmann::ordered_json::parse(R"({"id": "c", "after": ["b"], "then": [{"say": "c"}], "about": "C"})");
    ASSERT_TRUE(JsonEdit::Apply(text, {JsonEdit::Change::Insert("situations", entry)}, out, error)) << error;
    EXPECT_NE(out.find("    {\n      \"id\": \"c\",\n      \"after\": [\"b\"],\n      \"then\": [\n        {\n"
                       "          \"say\": \"c\"\n        }\n      ],\n      \"about\": \"C\"\n    }\n  ]\n}\n"),
              std::string::npos)
        << out;
}

// The things of a list anywhere in the file: put in and taken out again leaves every byte.
TEST(JsonEditTest, ItemsOfAListKeepEveryOtherByte) {
    const auto insert = [](const std::string& text, const std::string& at, size_t index, const char* value) {
        std::string out, error;
        EXPECT_TRUE(JsonEdit::InsertItem(text, at, index, ordered_json::parse(value), out, error)) << error;
        return out;
    };
    const auto remove = [](const std::string& text, const std::string& at, size_t index) {
        std::string out, error;
        EXPECT_TRUE(JsonEdit::RemoveItem(text, at, index, out, error)) << error;
        return out;
    };
    const std::string line = R"({ "a": [{ "then": [{ "x": 1 },  {"y": [2, "]"]} ] }] })";
    EXPECT_EQ(insert(line, "/a/0/then", 0, R"({"z": 3})"), R"({ "a": [{ "then": [{ "z": 3 }, { "x": 1 },  {"y": [2, "]"]} ] }] })");
    EXPECT_EQ(insert(line, "/a/0/then", 2, R"({"z": 3})"), R"({ "a": [{ "then": [{ "x": 1 },  {"y": [2, "]"]}, {"z": 3} ] }] })");
    for (size_t i = 0; i < 3; ++i) EXPECT_EQ(remove(insert(line, "/a/0/then", i, R"({"z": 3})"), "/a/0/then", i), line) << i;

    const std::string rows = "{\r\n  \"a\": [\r\n    {\r\n      \"x\": 1\r\n    },\r\n    { \"y\": 2 }\r\n  ]\r\n}\r\n";
    EXPECT_EQ(insert(rows, "/a", 0, R"({"z": 3})"),
              "{\r\n  \"a\": [\r\n    {\r\n      \"z\": 3\r\n    },\r\n    {\r\n      \"x\": 1\r\n    },\r\n    { \"y\": 2 }\r\n  ]\r\n}\r\n");
    EXPECT_EQ(insert(rows, "/a", 2, R"({"z": 3})"),
              "{\r\n  \"a\": [\r\n    {\r\n      \"x\": 1\r\n    },\r\n    { \"y\": 2 },\r\n    { \"z\": 3 }\r\n  ]\r\n}\r\n");
    for (size_t i = 0; i < 3; ++i) EXPECT_EQ(remove(insert(rows, "/a", i, R"({"z": 3})"), "/a", i), rows) << i;

    const std::string empty = R"({ "a": [] })";
    EXPECT_EQ(insert(empty, "/a", 0, R"({"z": 3})"), R"({ "a": [{ "z": 3 }] })");
    EXPECT_EQ(remove(insert(empty, "/a", 0, R"({"z": 3})"), "/a", 0), empty);

    std::string out, error;
    ASSERT_TRUE(JsonEdit::SwapItems(line, "/a/0/then", 1, 0, out, error)) << error;
    EXPECT_EQ(out, R"({ "a": [{ "then": [{"y": [2, "]"]},  { "x": 1 } ] }] })");
    EXPECT_FALSE(JsonEdit::InsertItem(line, "/a/0/then", 3, 1, out, error));
    EXPECT_FALSE(JsonEdit::RemoveItem(line, "/a/0/then", 2, out, error));
    EXPECT_FALSE(JsonEdit::RemoveItem(line, "/a/0", 0, out, error));   // not a list
}

// A list's only entry taken away leaves [], as it was before the entry came.
TEST(JsonEditTest, TheOnlyEntryLeavesAnEmptyList) {
    for (const std::string text : {"{ \"zones\": [] }\n", "{\n  \"zones\": []\n}\n"}) {
        const std::string one = Apply(text, {Change::Insert("zones", ordered_json::parse(R"({"id": "a", "map": "M"})"))});
        EXPECT_EQ(Apply(one, {Change::Remove("zones", "a")}), text);
    }
}
