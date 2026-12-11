#pragma once
// Shared setup for the headless game-logic tests.
#include "ActionRegistry.hpp"
#include "Character.hpp"
#include "MoveDatabase.hpp"
#include "Pokemon.hpp"
#include "PokemonDatabase.hpp"
#include "TypeChart.hpp"
#include <gtest/gtest.h>
#include <memory>
#include <string>
#include <vector>

// Loads the databases once per test binary (they are static singletons).
inline void InitDatabasesOnce() {
    static bool done = false;
    if (done) return;
    MoveDatabase::Init();
    PokemonDatabase::Init();
    TypeChart::Init();
    done = true;
}

// A species from pokemon.json at `level`, knowing exactly `moves`.
inline std::shared_ptr<Pokemon> MakePokemon(const std::string& species, int level,
                                            const std::vector<std::string>& moves) {
    auto p = PokemonDatabase::CreatePokemon(species, level);
    EXPECT_NE(p, nullptr) << species << " is not in pokemon.json";
    if (!p) return p;
    p->ClearMoves();
    for (const auto& m : moves) EXPECT_TRUE(p->LearnMove(m)) << m;
    return p;
}

// A Character without sprites, for game-rule tests.
class TestCharacter : public Character {
public:
    TestCharacter() : Character(0.0f, 0.0f) {}

protected:
    void LoadSprites() override {}
};

// An ActionScreen that records what actions asked of the screen.
class RecordingScreen : public ActionScreen {
public:
    std::vector<std::string> calls;   // "OpenShop", "Warp Lab 4 7", ...
    std::vector<ShopItem> shopItems;
    ActionArgs battleArgs;
    std::shared_ptr<Pokemon> starter;

    void OpenShop(const std::vector<ShopItem>& items) override {
        calls.push_back("OpenShop");
        shopItems = items;
    }
    void Warp(const std::string& mapFile, int x, int y) override {
        calls.push_back("Warp " + mapFile + " " + std::to_string(x) + " " + std::to_string(y));
    }
    void SetRespawnPointHere() override { calls.push_back("SetRespawnPointHere"); }
    void StartTrainerBattle(const ActionArgs& args) override {
        calls.push_back("StartTrainerBattle");
        battleArgs = args;
    }
    void OfferStarter(std::shared_ptr<Pokemon> p) override {
        calls.push_back("OfferStarter");
        starter = std::move(p);
    }
};

class GameDataTest : public ::testing::Test {
protected:
    void SetUp() override { InitDatabasesOnce(); }
};
