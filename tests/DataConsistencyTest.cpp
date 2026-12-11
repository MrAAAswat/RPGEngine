// Cross-checks the JSON files in Resources/ against each other. Names that
// don't resolve are skipped with a warning at load, so the game would still run;
// these tests catch them before that.
#include "ActionRegistry.hpp"
#include "NpcActions.hpp"
#include "ResourcePaths.hpp"
#include "TestHelpers.hpp"
#include "TypeChart.hpp"
#include <gtest/gtest.h>
#include <fstream>
#include <nlohmann/json.hpp>
#include <set>
#include <string>

using json = nlohmann::json;

namespace {

json LoadJson(const std::string& relativePath) {
    std::ifstream f(ResourcePaths::Root() + "/" + relativePath);
    EXPECT_TRUE(f.is_open()) << relativePath;
    if (!f.is_open()) return json::object();
    return json::parse(f);   // a parse error fails the test with the message
}

class DataConsistencyTest : public ::testing::Test {
protected:
    static void SetUpTestSuite() {
        s_Moves   = LoadJson("data/moves.json");
        s_Pokemon = LoadJson("data/pokemon.json");
        s_Species.clear();
        for (const auto& sp : s_Pokemon["species"]) s_Species.insert(sp["name"].get<std::string>());
    }
    static json s_Moves;
    static json s_Pokemon;
    static std::set<std::string> s_Species;
};
json DataConsistencyTest::s_Moves;
json DataConsistencyTest::s_Pokemon;
std::set<std::string> DataConsistencyTest::s_Species;

bool IsType(const std::string& name) {
    PokemonType t;
    return TypeChart::ParseType(name, t);
}

}  // namespace

TEST_F(DataConsistencyTest, EveryLearnsetMoveExists) {
    for (const auto& sp : s_Pokemon["species"])
        for (const auto& entry : sp["moves"])
            EXPECT_TRUE(s_Moves.contains(entry["move"].get<std::string>()))
                << sp["name"] << " learns missing move " << entry["move"];
}

TEST_F(DataConsistencyTest, EverySpeciesKnowsAMoveAtLevel5) {
    // Otherwise a low-level wild Pokemon can only Struggle.
    for (const auto& sp : s_Pokemon["species"]) {
        bool any = false;
        for (const auto& entry : sp["moves"])
            any = any || (entry["level"].get<int>() <= 5 &&
                          s_Moves.contains(entry["move"].get<std::string>()));
        EXPECT_TRUE(any) << sp["name"] << " knows no move at level 5";
    }
}

TEST_F(DataConsistencyTest, EvolutionsExist) {
    for (const auto& sp : s_Pokemon["species"]) {
        if (!sp.contains("evolvesTo")) continue;
        const std::string target = sp["evolvesTo"].get<std::string>();
        EXPECT_TRUE(s_Species.count(target)) << sp["name"] << " evolves into missing " << target;
        EXPECT_GT(sp.value("evolveLevel", 0), 1) << sp["name"] << " has no evolveLevel";
    }
}

TEST_F(DataConsistencyTest, SpeciesTypesAreValid) {
    for (const auto& sp : s_Pokemon["species"]) {
        EXPECT_TRUE(IsType(sp["type1"].get<std::string>())) << sp["name"];
        const std::string t2 = sp.value("type2", "NONE");
        EXPECT_TRUE(t2 == "NONE" || IsType(t2)) << sp["name"] << " type2 " << t2;
    }
}

TEST_F(DataConsistencyTest, MovesAreWellFormed) {
    const std::set<std::string> categories = {"PHYSICAL", "SPECIAL", "STATUS"};
    const std::set<std::string> effects = {"NONE", "POISON", "BURN", "PARALYSIS", "SLEEP", "FREEZE"};
    for (const auto& [name, m] : s_Moves.items()) {
        EXPECT_TRUE(IsType(m.value("type", ""))) << name;
        EXPECT_TRUE(categories.count(m.value("category", ""))) << name;
        EXPECT_GT(m.value("pp", 0), 0) << name;
        const int acc = m.value("accuracy", 100);
        EXPECT_TRUE(acc >= 0 && acc <= 100) << name;
        EXPECT_TRUE(effects.count(m.value("effect", "NONE"))) << name;
    }
}

TEST_F(DataConsistencyTest, StatChangesAreWellFormed) {
    const std::set<std::string> stats = {"ATTACK",  "DEFENSE",  "SP_ATTACK", "SP_DEFENSE",
                                         "SPEED",   "ACCURACY", "EVASION"};
    for (const auto& [name, m] : s_Moves.items()) {
        if (!m.contains("stats")) continue;
        EXPECT_FALSE(m["stats"].empty()) << name;
        for (const auto& [stat, stages] : m["stats"].items()) {
            EXPECT_TRUE(stats.count(stat)) << name << ": " << stat;
            const int n = stages.get<int>();
            EXPECT_TRUE(n != 0 && n >= -6 && n <= 6) << name << ": " << stat;
        }
        const std::string target = m.value("statTarget", "TARGET");
        EXPECT_TRUE(target == "TARGET" || target == "SELF") << name;
        const int chance = m.value("statChance", 100);
        EXPECT_TRUE(chance > 0 && chance <= 100) << name;
    }
}

// A status move with no status, no stat change and no note would silently do
// nothing in battle ("But nothing happened!"); say why in its note.
TEST_F(DataConsistencyTest, StatusMovesDoSomethingOrSayWhyNot) {
    for (const auto& [name, m] : s_Moves.items()) {
        if (m.value("category", "") != "STATUS" || name == "Splash") continue;
        const bool hasEffect = m.value("effect", "NONE") != "NONE" || m.contains("stats");
        EXPECT_TRUE(hasEffect || m.contains("note")) << name;
    }
}

TEST_F(DataConsistencyTest, EncounterSpeciesExist) {
    json enc = LoadJson("data/encounters.json");
    for (const auto& [map, list] : enc["encounters"].items())
        for (const auto& e : list)
            EXPECT_TRUE(s_Species.count(e["species"].get<std::string>()))
                << map << " has missing species " << e["species"];
}

TEST_F(DataConsistencyTest, TrainerSpeciesExist) {
    json trainers = LoadJson("trainers.json");
    for (const auto& [id, t] : trainers["trainers"].items())
        for (const auto& member : t["party"])
            EXPECT_TRUE(s_Species.count(member["species"].get<std::string>()))
                << id << " has missing species " << member["species"];
}

TEST_F(DataConsistencyTest, TypeChartCoversAll18Types) {
    json chart = LoadJson("data/types.json");
    int rows = 0;
    for (const auto& [attack, row] : chart.items()) {
        if (attack.rfind("_", 0) == 0) continue;
        ++rows;
        EXPECT_TRUE(IsType(attack)) << attack;
        for (const auto& [defend, value] : row.items()) {
            EXPECT_TRUE(IsType(defend)) << attack << " -> " << defend;
            const float v = value.get<float>();
            EXPECT_TRUE(v == 0.0f || v == 0.5f || v == 2.0f)
                << attack << " -> " << defend << " = " << v << " (1x pairs are left out)";
        }
    }
    EXPECT_EQ(rows, 18);
}

TEST_F(DataConsistencyTest, EveryNpcActionIsRegistered) {
    RecordingScreen screen;
    ActionRegistry registry;
    RegisterEngineActions(registry, screen);
    NpcActions::RegisterPokemonActions(registry, screen);
    for (const auto& error : CheckNpcActions(LoadJson("data/npcs.json"), registry))
        ADD_FAILURE() << error;
}

TEST_F(DataConsistencyTest, NpcActionDataIsValid) {
    InitDatabasesOnce();
    for (const auto& npc : LoadJson("data/npcs.json")["npcs"]) {
        const std::string action = npc.value("action", "");
        const std::string data = npc.value("actionData", "");
        const std::string where = "npcs.json: NPC " + npc.value("id", json()).dump() + ": ";
        if (action == "WARP") {
            EXPECT_TRUE(ParseWarp(data).has_value()) << where << "bad WARP target \"" << data << '"';
        }
        if (action == "SELECT_STARTER") {
            EXPECT_NE(NpcActions::CreateStarter(data), nullptr)
                << where << "\"" << data << "\" is not a starter";
        }
        if (action == "GIVE_ITEM" || action == "CHECK_ITEM") {
            EXPECT_FALSE(data.empty()) << where << action << " without an item";
        }
    }
}
