// The content tools (--check, --schema, --story-report, --map-text) on the
// game's real content, without a window.
#include "ContentTools.hpp"
#include "TestHelpers.hpp"

#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;
using json = nlohmann::json;

class ContentToolsTest : public GameDataTest {
protected:
    ContentTools::GameRuleSet rules;
};

TEST_F(ContentToolsTest, TheGamesContentHasNoProblems) {
    for (const auto& problem : ContentTools::CheckAll()) ADD_FAILURE() << problem;
}

TEST_F(ContentToolsTest, EveryRuleKindIsDocumented) {
    // The schema and the story report are built from these descriptions.
    for (const auto& kinds : {rules.Get().ConditionKinds(), rules.Get().EffectKinds()})
        for (const auto& kind : kinds) {
            if (kind == "all" || kind == "any" || kind == "not" || kind == "if") continue;   // built in
            const KindInfo* info = rules.Get().Info(kind);
            ASSERT_NE(info, nullptr) << kind << " has no Describe() call";
            EXPECT_FALSE(info->summary.empty()) << kind;
            EXPECT_FALSE(info->argument.empty()) << kind;
        }
}

// Resources/schemas is generated: regenerate with
//   RPGEngine --schema Resources/schemas
TEST_F(ContentToolsTest, CommittedSchemasMatchTheRules) {
    const std::pair<const char*, json> schemas[] = {
        {"npcs.schema.json", ContentTools::NpcsSchema(rules.Get())},
        {"triggers.schema.json", ContentTools::TriggersSchema(rules.Get())},
    };
    for (const auto& [file, generated] : schemas) {
        std::ifstream f(fs::u8path(ResourcePath(std::string("/schemas/") + file)));
        ASSERT_TRUE(f.is_open()) << file;
        EXPECT_EQ(json::parse(f), generated)
            << "Resources/schemas/" << file << " is out of date: run RPGEngine --schema Resources/schemas";
    }
}

TEST_F(ContentToolsTest, SchemasListEveryKindAndEvent) {
    const json npcs = ContentTools::NpcsSchema(rules.Get());
    const json& effects = npcs["definitions"]["effect"]["properties"];
    for (const auto& kind : rules.Get().EffectKinds()) EXPECT_TRUE(effects.contains(kind)) << kind;
    const json& conditions = npcs["definitions"]["condition"]["properties"];
    for (const auto& kind : rules.Get().ConditionKinds()) EXPECT_TRUE(conditions.contains(kind)) << kind;
    EXPECT_EQ(ContentTools::TriggersSchema(rules.Get())["properties"]["triggers"]["items"]["properties"]["on"]["enum"],
              json(rules.Get().EventTypes()));
}

TEST_F(ContentToolsTest, StoryReportFollowsFlagsAndClues) {
    const std::string report = ContentTools::StoryReport(rules.Get());
    EXPECT_NE(report.find("None: everything that is read is set somewhere."), std::string::npos) << report;
    // The case files on the office table set took_case_file; NPC 115 reads it.
    const auto row = report.find("| `took_case_file` |");
    ASSERT_NE(row, std::string::npos);
    const std::string line = report.substr(row, report.find('\n', row) - row);
    EXPECT_NE(line.find("NPC 116"), std::string::npos) << line;
    EXPECT_NE(line.find("NPC 115"), std::string::npos) << line;
    // A clue added by a trigger.
    EXPECT_NE(report.find("| `ta_handed_over_card` | trigger \"first_clue\" then |"), std::string::npos);
    EXPECT_NE(report.find("```mermaid"), std::string::npos);
}

TEST_F(ContentToolsTest, MapTextShowsNpcsAndWarps) {
    std::string error;
    const std::string text = ContentTools::MapText("StartLab", error);
    EXPECT_TRUE(error.empty()) << error;
    EXPECT_NE(text.find("StartLab (13x13)"), std::string::npos) << text;
    EXPECT_NE(text.find("N (3, 3) NPC 119"), std::string::npos) << text;
    EXPECT_NE(text.find("W (4, 11) warp to StartTown"), std::string::npos) << text;

    ContentTools::MapText("Nowhere", error);
    EXPECT_NE(error.find("no map \"Nowhere\""), std::string::npos);
}
