// The content tools (--check, --schema, --story-report, --map-text) on the
// game's real content, without a window.
#include "ContentTools.hpp"
#include "MapFixture.hpp"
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

TEST_F(ContentToolsTest, WarningsAreReportedButDontFail) {
    Fixture f;   // prop 8 is 16x200
    std::vector<std::string> errors;
    const MapCatalog catalog = MapCatalog::Load(f.Root(), errors);
    EXPECT_EQ(ContentTools::CheckWarnings(catalog, f.images),
              std::vector<std::string>{"props.json: prop 8 (Tower.png): 400 world units from its centre to its edge, "
                                       "more than the 383 the game keeps drawn off-screen; it pops in at the screen edge"});
    // Too tall isn't an error; the only one is the fixture's NPC without a sprite.
    EXPECT_EQ(ContentTools::CheckImages(catalog, f.images),
              std::vector<std::string>{"npcs.json: NPC 105: no sprite for texture \"Foo\" (the game draws Grant)"});
    EXPECT_TRUE(ContentTools::CheckAll().empty());
}

TEST_F(ContentToolsTest, CheckImagesNamesTheField) {
    Fixture f;
    f.images.problems[f.Root() + "/props/Box.png"] = "grayscale PNG";
    f.images.sizes.erase(f.Root() + "/tiles/Grass1.png");
    f.images.problems[f.Root() + "/npcs/Chief_Down.png"] = "skewed";
    std::vector<std::string> errors;
    const auto found = ContentTools::CheckImages(MapCatalog::Load(f.Root(), errors), f.images);
    auto has = [&](const std::string& s) { return std::find(found.begin(), found.end(), s) != found.end(); };
    EXPECT_TRUE(has("props.json: prop 7: textures[0] \"Box.png\": grayscale PNG"));
    EXPECT_TRUE(has("tiles.json: tile 0: texture \"Grass1.png\": can't load " + f.Root() + "/tiles/Grass1.png"));
    EXPECT_TRUE(has("npcs.json: NPC 103: texture \"Chief_Down.png\": skewed"));
}

TEST_F(ContentToolsTest, WarpCellsAreChecked) {
    Fixture f;
    std::vector<std::string> errors;
    const MapCatalog catalog = MapCatalog::Load(f.Root(), errors);
    EXPECT_EQ(ContentTools::CheckWarps(catalog),
              (std::vector<std::string>{
                  "connections.txt:2: T 0 0 -> X 1 1: T 0 0 has no door (990) next to it, so the warp can never trigger",
                  "connections.txt:4: T 3 2 -> X 1 1: T 3 2 is not walkable (prop 999 WALL), so the warp can never trigger",
                  "connections.txt:6: X 2 0 -> T 3 2: it lands on a cell that is not walkable (prop 999 WALL)"}));
    // The same words as the preview, and typos in both names of a line.
    f.Connections("T 2 0 -> X 99 9\nnonsense\nOffise 1 1 -> Nowhere 2 2\n");
    EXPECT_EQ(ContentTools::CheckWarps(catalog),
              (std::vector<std::string>{
                  "connections.txt:2: expected \"src x y -> dst x y\"",
                  "connections.txt:1: T 2 0 -> X 99 9: 99 9 is outside X, which is 3x2 cells (x 0-2, y 0-1)",
                  "connections.txt:3: Offise 1 1 -> Nowhere 2 2: there is no map \"Offise\"",
                  "connections.txt:3: Offise 1 1 -> Nowhere 2 2: there is no map \"Nowhere\""}));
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
    for (const auto& [name, generated] : ContentTools::AllSchemas(rules)) {
        const std::string file = name + ".schema.json";
        std::ifstream f(fs::u8path(ResourcePath("/schemas/" + file)));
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
    const std::string report = ContentTools::StoryReport(rules);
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

TEST_F(ContentToolsTest, CheckMapsAgreesWithTheMapPreview) {
    Fixture f;
    f.Map("A", "0,0\n0,0\n", "-1,5a\n-1,-1\n\n\n");   // a typo; blank lines at the end are fine
    f.Map("B", "0,77\n0,0\n", "-1,-1\n\n-1,-1\n");     // an unknown tile; a blank line inside
    std::vector<std::string> errors;
    const MapCatalog catalog = MapCatalog::Load(f.Root(), errors);
    const auto found = ContentTools::CheckMaps(catalog);
    const std::vector<std::string> expected = {
        "A_props.csv:1: not a number: \"5a\" at A (x 1, y 0) = line 1, field 2",
        "B_props.csv:2: this row has 0 cells, the others have 2",
        "B_ground.csv:1: unknown id 77 at B (x 1, y 0) = line 1, field 2",
        "T_props.csv:2: unknown id 5620 at T (x 1, y 1) = line 2, field 2"};
    EXPECT_EQ(found, expected);
}

TEST_F(ContentToolsTest, CheckImagesLooksAtEveryLookOfAnNpc) {
    Fixture f;
    f.Data("npcs.json", R"({"npcs": [{"id": 103, "texture": "Chief", "looks": [{"texture": "Chief_Wet"}]}]})");
    std::vector<std::string> errors;
    EXPECT_EQ(ContentTools::CheckImages(MapCatalog::Load(f.Root(), errors), f.images),
              std::vector<std::string>{"npcs.json: NPC 103: no sprite for texture \"Chief_Wet\" (the game draws Grant)"});
}

TEST_F(ContentToolsTest, ItemsCanHaveTheirOwnWordsWhenFound) {
    const auto file = std::filesystem::temp_directory_path() / "rpgengine_items_found.json";
    std::ofstream(file) << R"({"items": [{"id": 1, "name": "Test shell", "found": ["A shell.", "It hums."]}, {"id": 2, "name": "Test stone"}]})";
    ItemDatabase::Load(file.u8string());
    std::filesystem::remove(file);
    EXPECT_EQ(ItemDatabase::GetProperties("Test shell").FoundLines(), (std::vector<std::string>{"A shell.", "It hums."}));
    EXPECT_EQ(ItemDatabase::GetProperties("Test stone").FoundLines(), std::vector<std::string>{"Obtained 1x Test stone!"});
}

TEST_F(ContentToolsTest, CheckImagesReportsCorruptNpcImages) {
    Fixture f;
    const std::string npcs = f.Root() + "/npcs/";
    f.images.corrupt = {npcs + "Foo_Down.png", npcs + "Chief_Down2.png"};
    std::vector<std::string> errors;
    const auto found = ContentTools::CheckImages(MapCatalog::Load(f.Root(), errors), f.images);
    EXPECT_EQ(found, (std::vector<std::string>{
                         "npcs.json: NPC 103: texture \"Chief_Down2.png\": can't load " + npcs + "Chief_Down2.png",
                         "npcs.json: NPC 105: texture \"Foo_Down.png\": can't load " + npcs + "Foo_Down.png"}));
}
