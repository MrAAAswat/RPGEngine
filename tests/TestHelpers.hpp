#pragma once
// Shared setup for the headless game-logic tests.
#include "Rules.hpp"
#include "Character.hpp"
#include "ItemDatabase.hpp"
#include "ResourcePaths.hpp"
#include <gtest/gtest.h>
#include <memory>
#include <string>
#include <vector>

// Loads the game data once per test binary (the databases are static).
inline void InitDatabasesOnce() {
    static bool done = false;
    if (done) return;
    ItemDatabase::Load(ResourcePath("/data/items.json"));
    done = true;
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

    void OpenShop(const std::vector<ShopItem>& items) override {
        calls.push_back("OpenShop");
        shopItems = items;
    }
    void Warp(const std::string& mapFile, int x, int y) override {
        calls.push_back("Warp " + mapFile + " " + std::to_string(x) + " " + std::to_string(y));
    }
    void StartDialogue(const std::string& id) override { calls.push_back("StartDialogue " + id); }
    void OpenScreen(const std::string& name) override { calls.push_back("OpenScreen " + name); }
};

class GameDataTest : public ::testing::Test {
protected:
    void SetUp() override { InitDatabasesOnce(); }
};
