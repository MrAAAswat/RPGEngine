// RuleForm: a conditions or effects value as rows a person can change, and
// KindCatalog, what the form offers. Every rule of The Finals goes through it.
#include "ContentTools.hpp"
#include "ResourcePaths.hpp"
#include "RuleForm.hpp"
#include "TestHelpers.hpp"

#include <gtest/gtest.h>

#include <set>

#include <fstream>

using nlohmann::ordered_json;
using Mode = RuleForm::Mode;

namespace {

struct Value {
    std::string where;
    Mode mode;
    ordered_json value;
};

// Every conditions and effects value in the game's data files: "if" and "visibleIf" hold
// conditions, "then" and "else" effects (what is inside one is the form's to walk).
std::vector<Value> FinalsRules() {
    std::vector<Value> out;
    std::function<void(const ordered_json&, const std::string&)> walk = [&](const ordered_json& j, const std::string& at) {
        if (j.is_object()) {
            for (const auto& [key, v] : j.items()) {
                if (key == "if" || key == "visibleIf" || key == "when") out.push_back({at + "/" + key, Mode::CONDITIONS, v});
                else if (key == "then" || key == "else") out.push_back({at + "/" + key, Mode::EFFECTS, v});
                else walk(v, at + "/" + key);
            }
        } else if (j.is_array()) {
            for (size_t i = 0; i < j.size(); ++i) walk(j[i], at + "/" + std::to_string(i));
        }
    };
    for (const char* file : {"npcs.json", "dialogues.json", "triggers.json", "case.json", "story.json"}) {
        std::ifstream in(ResourcePath(std::string("data/") + file));
        const ordered_json data = ordered_json::parse(in);
        walk(data, file);
    }
    return out;
}

// What Add makes of a value: lists where one entry stood alone (a not keeps its one).
ordered_json Normal(const ordered_json& value, Mode mode);
ordered_json NormalEntry(const ordered_json& e, Mode mode) {
    if (!e.is_object()) return e;
    ordered_json out = ordered_json::object();
    if (mode == Mode::EFFECTS && e.contains("if")) {
        for (const auto& [key, v] : e.items()) out[key] = Normal(v, key == "if" ? Mode::CONDITIONS : Mode::EFFECTS);
        return out;
    }
    const std::string kind = e.begin().key();
    if (mode == Mode::CONDITIONS && (kind == "all" || kind == "any")) out[kind] = Normal(e.begin().value(), mode);
    else if (mode == Mode::CONDITIONS && kind == "not") out[kind] = NormalEntry(e.begin().value(), mode);
    else out = e;
    return out;
}
ordered_json Normal(const ordered_json& value, Mode mode) {
    if (value.is_object()) return ordered_json::array({NormalEntry(value, mode)});
    ordered_json out = ordered_json::array();
    for (const auto& e : value) out.push_back(NormalEntry(e, mode));
    return out;
}

// Builds `value`'s entries again into the container `at` of `form`, through its own changes only.
void Rebuild(RuleForm& form, const std::string& at, const ordered_json& value, Mode mode, bool slot = false) {
    auto entry = [&](const ordered_json& e) {
        const bool isIf = mode == Mode::EFFECTS && e.contains("if");
        const std::string kind = isIf ? "if" : e.begin().key();
        const auto path = form.Add(at, kind);
        ASSERT_TRUE(path) << at << " " << kind;
        if (isIf) {
            Rebuild(form, *path + "/if", e["if"], Mode::CONDITIONS);
            for (const char* s : {"then", "else"})
                if (e.contains(s)) Rebuild(form, *path + "/" + s, e[s], Mode::EFFECTS);
        } else if (mode == Mode::CONDITIONS && (kind == "all" || kind == "any")) {
            Rebuild(form, *path + "/" + kind, e.begin().value(), mode);
        } else if (mode == Mode::CONDITIONS && kind == "not") {
            Rebuild(form, *path + "/not", e.begin().value(), mode, true);
        } else {
            ASSERT_TRUE(form.SetArg(*path, e.begin().value())) << *path;
        }
    };
    if (value.is_object() && !value.empty()) entry(value);
    else if (value.is_array())
        for (const auto& e : value) entry(e);
    (void)slot;
}

}  // namespace

class RuleFormTest : public ::testing::Test {
protected:
    void SetUp() override { InitDatabasesOnce(); }
    ContentTools::GameRuleSet set;
    const Rules& rules = set.Get();
};

TEST_F(RuleFormTest, RoundTripsEveryRuleInTheFinals) {
    const auto all = FinalsRules();
    EXPECT_GT(all.size(), 80u);   // 89 when written
    size_t rows = 0;
    for (const auto& v : all) {
        RuleForm form(rules, v.mode, v.value, v.where);
        EXPECT_EQ(form.Value(), v.value) << v.where;
        EXPECT_TRUE(form.Errors().empty()) << v.where << ": " << form.Errors().front();
        for (const auto& row : form.Rows()) {
            EXPECT_EQ(row.error, "") << v.where << row.path;
            EXPECT_NE(row.kind, "?") << v.where << row.path;
            ++rows;
        }
        // The same value, made again with the form's own Add and SetArg.
        RuleForm again(rules, v.mode, ordered_json::array(), v.where);
        Rebuild(again, "", v.value, v.mode);
        EXPECT_EQ(again.Value(), Normal(v.value, v.mode)) << v.where;
    }
    EXPECT_GT(rows, 110u);   // 126
}

TEST_F(RuleFormTest, AddUsesTheSpecDefault) {
    RuleForm conditions(rules, Mode::CONDITIONS, nullptr, "test");
    EXPECT_EQ(conditions.Add("", "case_outcome"), std::optional<std::string>("/0"));
    EXPECT_EQ(conditions.Add("", "flag"), std::optional<std::string>("/1"));
    EXPECT_FALSE(conditions.Add("", "set_flag"));   // an effect
    EXPECT_FALSE(conditions.Add("/7", "flag"));
    EXPECT_EQ(conditions.Value(), ordered_json::parse(R"([{"case_outcome": "solved"}, {"flag": ""}])"));
    const auto rows = conditions.Rows();
    ASSERT_EQ(rows.size(), 2u);
    EXPECT_EQ(rows[0].error, "");
    EXPECT_NE(rows[1].error.rfind("flag: ", 0), std::string::npos) << rows[1].error;   // a name is still to be chosen

    RuleForm effects(rules, Mode::EFFECTS, ordered_json::parse(R"({"say": "Hm."})"), "test");
    EXPECT_EQ(effects.Add("", "shop"), std::optional<std::string>("/1"));   // one entry becomes a list
    EXPECT_EQ(effects.Add("", "if"), std::optional<std::string>("/2"));
    EXPECT_EQ(effects.Value(), ordered_json::parse(R"([{"say": "Hm."}, {"shop": []}, {"if": [], "then": []}])"));
    EXPECT_EQ(RuleForm::Default(ArgSpec::Integer(1)), 1);
    EXPECT_EQ(RuleForm::Default(ArgSpec::Object({ArgSpec::Name("item").Key("item"), ArgSpec::Integer(1).Key("n").Optional()})),
              ordered_json::parse(R"({"item": ""})"));
}

TEST_F(RuleFormTest, WrapInNotAndIfThenElse) {
    RuleForm c(rules, Mode::CONDITIONS, ordered_json::parse(R"([{"flag": "a"}, {"all": [{"flag": "b"}]}])"), "test");
    ASSERT_TRUE(c.Wrap("/0", "not"));
    EXPECT_FALSE(c.Add("/0/not", "flag"));   // a not holds one
    ASSERT_TRUE(c.SetKind("/1", "any"));     // keeps its entries
    ASSERT_TRUE(c.SetKind("/0/not", "not_flag"));   // keeps "a"
    EXPECT_EQ(c.Value(), ordered_json::parse(R"([{"not": {"not_flag": "a"}}, {"any": [{"flag": "b"}]}])"));
    auto rows = c.Rows();
    ASSERT_EQ(rows.size(), 4u);
    EXPECT_EQ(rows[1].path, "/0/not");
    EXPECT_EQ(rows[1].depth, 1);
    EXPECT_EQ(rows[3].path, "/1/any/0");
    ASSERT_TRUE(c.Remove("/0/not"));
    EXPECT_EQ(c.Rows()[0].error, "not: choose the condition it turns around");
    EXPECT_EQ(c.Add("/0/not", "flag"), std::optional<std::string>("/0/not"));
    ASSERT_TRUE(c.Move("/1", -1));
    EXPECT_EQ(c.Value()[0], ordered_json::parse(R"({"any": [{"flag": "b"}]})"));
    EXPECT_FALSE(c.Move("/0", -1));

    RuleForm e(rules, Mode::EFFECTS, ordered_json::parse(R"([{"set_flag": "x"}])"), "test");
    ASSERT_TRUE(e.Wrap("/0", "if"));
    EXPECT_FALSE(e.Wrap("/0/then/0", "not"));
    ASSERT_TRUE(e.Add("/0/if", "flag"));
    ASSERT_TRUE(e.Add("/0/else", "say"));   // makes the else
    std::vector<std::string> kinds;
    for (const auto& row : e.Rows()) kinds.push_back(row.kind + (row.section ? ":" : ""));
    EXPECT_EQ(kinds, (std::vector<std::string>{"if", "flag", "then:", "set_flag", "else:", "say"}));
    ASSERT_TRUE(e.RemoveSection("/0", "else"));
    EXPECT_EQ(e.Value(), ordered_json::parse(R"([{"if": [{"flag": ""}], "then": [{"set_flag": "x"}]}])"));
    ASSERT_TRUE(e.SetKind("/0/then/0", "give_item"));   // "x" is no item: the default instead
    EXPECT_EQ(e.Value()[0]["then"][0], ordered_json::parse(R"({"give_item": ""})"));
}

TEST_F(RuleFormTest, ErrorsMatchCheckText) {
    const ordered_json value = ordered_json::parse(R"([{"give_item": "Lamb"}, {"if": [{"flag": "a"}]}, {"dance": 1}])");
    RuleForm form(rules, Mode::EFFECTS, value, "npcs.json: NPC 103: then");
    std::vector<std::string> expected;
    rules.ParseEffects(nlohmann::json(value), "npcs.json: NPC 103: then", expected);
    EXPECT_EQ(form.Errors(), expected);
    ASSERT_EQ(expected.size(), 3u);
    EXPECT_EQ(expected[0], "npcs.json: NPC 103: then[0]: give_item: unknown item \"Lamb\" (not in items.json)");
    const auto rows = form.Rows();
    ASSERT_EQ(rows.size(), 4u);   // give_item, if, its flag, dance
    EXPECT_EQ(rows[0].error, "give_item: unknown item \"Lamb\" (not in items.json)");
    EXPECT_EQ(rows[1].error, "an if needs \"then\" or \"else\"");
    EXPECT_EQ(rows[2].error, "");
    EXPECT_EQ(rows[3].error, "unknown effect \"dance\"");

    // What holds now.
    TestCharacter player;
    GameContext game{player};
    game.SetFlag("a", true);
    RuleForm c(rules, Mode::CONDITIONS, ordered_json::parse(R"([{"flag": "a"}, {"not": {"flag": "a"}}])"), "test");
    const auto holds = c.Explain(game);
    ASSERT_EQ(holds.size(), 3u);
    EXPECT_EQ(holds[0], std::make_pair(std::string("/0"), true));
    EXPECT_EQ(holds[1], std::make_pair(std::string("/1"), false));
    EXPECT_EQ(holds[2], std::make_pair(std::string("/1/not"), true));
}

TEST_F(RuleFormTest, CatalogListsKnownClues) {
    KindCatalog catalog(rules);
    const auto clues = catalog.Names("clue");
    EXPECT_NE(std::find(clues.begin(), clues.end(), "torn_newspapers"), clues.end());
    EXPECT_EQ(catalog.Choices(catalog.Info("has_clue")->spec), clues);
    EXPECT_EQ(catalog.Choices(catalog.Info("case_outcome")->spec), (std::vector<std::string>{"solved", "weak", "wrong"}));
    const auto conditions = catalog.Kinds(Mode::CONDITIONS);
    ASSERT_GE(conditions.size(), 4u);
    EXPECT_EQ(std::vector<std::string>(conditions.begin(), conditions.begin() + 3), (std::vector<std::string>{"all", "any", "not"}));
    EXPECT_NE(std::find(conditions.begin(), conditions.end(), "has_clue"), conditions.end());
    const auto effects = catalog.Kinds(Mode::EFFECTS);
    EXPECT_EQ(effects.front(), "if");
    EXPECT_NE(std::find(effects.begin(), effects.end(), "add_clue"), effects.end());
    EXPECT_EQ(std::find(effects.begin(), effects.end(), "has_clue"), effects.end());
    // Names only a tool knows, such as every flag the story uses.
    EXPECT_TRUE(catalog.Names("flag").empty());
    catalog.AddNames("flag", {"met_ta1", "met_ta1", "case_assigned"});
    EXPECT_EQ(catalog.Names("flag"), (std::vector<std::string>{"case_assigned", "met_ta1"}));
    EXPECT_NE(catalog.Summary("not"), "");
}

// The kinds an ending or a choice needs have words; the others keep their names.
TEST_F(RuleFormTest, KindsHavePlainWords) {
    KindCatalog catalog(rules);
    EXPECT_EQ(catalog.Label("set_flag"), "remember (set_flag)");
    EXPECT_EQ(catalog.Label("has_clue"), "has_clue");
    EXPECT_EQ(catalog.Label("any"), "any");
    EXPECT_EQ(catalog.Label("no_such_kind"), "no_such_kind");
    catalog.simple = true;
    EXPECT_EQ(catalog.Label("has_clue"), "has_clue");
    std::set<std::string> words;
    for (const char* kind : {"flag", "not_flag", "has_item", "set_flag", "give_item", "take_item", "say", "ending"}) {
        ASSERT_TRUE(catalog.Info(kind)) << kind;
        EXPECT_EQ(catalog.Label(kind), catalog.Info(kind)->plain);
        EXPECT_NE(catalog.Label(kind), "") << kind;
        EXPECT_EQ(catalog.Label(kind) == kind, std::string(kind) == "say") << kind;
        EXPECT_TRUE(words.insert(catalog.Label(kind)).second) << "two kinds are called " << catalog.Label(kind);
    }
}

// What the form's boxes show of an argument gives the argument back, for every rule of the game.
TEST_F(RuleFormTest, ArgValuesGiveBackWhatTheyRead) {
    size_t seen = 0;
    for (const auto& v : FinalsRules()) {
        RuleForm form(rules, v.mode, v.value, v.where);
        for (const auto& row : form.Rows()) {
            const KindInfo* info = rules.Info(row.kind);
            if (!info) continue;
            const ordered_json& arg = row.arg;
            switch (info->spec.type) {
            case ArgSpec::Type::NAMES:
                EXPECT_EQ(ArgValue::FromList(ArgValue::Split(ArgValue::Join(ArgValue::List(arg), ", "), ','), arg), arg) << v.where;
                ++seen;
                break;
            case ArgSpec::Type::LINES:
                EXPECT_EQ(ArgValue::FromList(ArgValue::Split(ArgValue::Join(ArgValue::List(arg), "\n"), '\n'), arg), arg) << v.where;
                ++seen;
                break;
            case ArgSpec::Type::ITEM: EXPECT_EQ(ArgValue::FromItem(ArgValue::Item(arg), arg), arg) << v.where; ++seen; break;
            case ArgSpec::Type::MAP_CELL: EXPECT_EQ(ArgValue::FromCell(ArgValue::MapCell(arg)), arg) << v.where; ++seen; break;
            default: break;
            }
        }
    }
    EXPECT_GT(seen, 30u);
    // And a change gives the shape it needs.
    EXPECT_EQ(ArgValue::FromList({"a", "b"}, "a"), ordered_json::parse(R"(["a", "b"])"));
    EXPECT_EQ(ArgValue::FromList({"a"}, ordered_json::parse(R"(["a", "b"])")), "a");
    EXPECT_EQ(ArgValue::FromItem({"Key", 2}, "Key"), ordered_json::parse(R"({"item": "Key", "count": 2})"));
    EXPECT_EQ(ArgValue::FromItem({"Key", 1}, ordered_json::parse(R"({"item": "Key", "count": 2})")),
              ordered_json::parse(R"({"item": "Key", "count": 1})"));
    EXPECT_EQ(ArgValue::FromItem({"Map", 1}, "Key"), "Map");
    EXPECT_EQ(ArgValue::FromCell({"Study", 3, 4}), "Study 3 4");
}

TEST_F(RuleFormTest, DescribeReadsAsTheRowsDo) {
    const auto then = ordered_json::parse(R"([{"if": [{"not_flag": "met_ta1"}, {"not": {"has_item": "StudentCard"}}],
        "then": [{"give_item": "StudentCard"}, {"set_flag": "met_ta1"}], "else": [{"set_flag": "met_ta1"}]}])");
    EXPECT_EQ(RuleForm::Describe(then, Mode::EFFECTS),
              "if not_flag met_ta1 and not has_item StudentCard then give_item StudentCard; set_flag met_ta1 else set_flag met_ta1");
    EXPECT_EQ(RuleForm::Describe(ordered_json::parse(R"({"any": [{"flag": "a"}, {"flag": "b"}]})"), Mode::CONDITIONS), "(flag a or flag b)");
    EXPECT_EQ(RuleForm::Describe(ordered_json::parse(R"([{"set_flag": ["a", "b"]}, {"give_item": {"item": "Key", "count": 2}}])"), Mode::EFFECTS),
              "set_flag a, b; give_item {\"item\":\"Key\",\"count\":2}");
    EXPECT_EQ(RuleForm::Describe(nullptr, Mode::CONDITIONS), "always");
    EXPECT_EQ(RuleForm::Describe(ordered_json::array(), Mode::EFFECTS), "nothing");
}