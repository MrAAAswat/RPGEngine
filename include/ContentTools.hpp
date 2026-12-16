#pragma once
// Tools for people and agents who write game content (RPGEngine --check,
// --schema, --story-report, --map-text). No SDL or GL: they run without a
// window and are tested headlessly. Everything is read from ResourcePaths::Root().
#include "Casebook.hpp"
#include "Rules.hpp"

#include <nlohmann/json.hpp>
#include <string>
#include <vector>

namespace ContentTools {

// The rules the game registers (engine + Casebook), with a screen that does
// nothing: for checking and documenting content, not for playing.
class GameRuleSet {
public:
    GameRuleSet();
    const Rules& Get() const { return m_Rules; }

private:
    class NoScreen : public ActionScreen {
    public:
        void OpenShop(const std::vector<ShopItem>&) override {}
        void Warp(const std::string&, int, int) override {}
    };
    NoScreen m_Screen;
    Casebook m_Casebook;
    Rules m_Rules;
};

// ---- Maps and warps, shared by the checks and the map preview ----

// One line of maps/connections.txt: "from fx fy -> to tx ty".
struct Warp {
    int line;
    std::string from;
    int fx, fy;
    std::string to;
    int tx, ty;
};
// Map names: every <Name>_ground.csv in <root>/maps, sorted.
std::vector<std::string> MapNames(const std::string& root);
std::vector<std::string> MapNames();   // in ResourcePaths::Root()
// connections.txt; malformed lines go to `errors` when it isn't null.
std::vector<Warp> ReadWarps(const std::string& root, std::vector<std::string>* errors);
std::vector<Warp> ReadWarps(std::vector<std::string>* errors);   // in ResourcePaths::Root()

// ---- --check: every problem as "file: where: problem" ----

std::vector<std::string> CheckNpcs(const Rules& rules);       // npcs.json
std::vector<std::string> CheckTriggers(const Rules& rules);   // triggers.json
std::vector<std::string> CheckItems();                        // items.json categories
std::vector<std::string> CheckIds();      // ids unique across props, NPCs and items
std::vector<std::string> CheckMaps();     // layer sizes, known ids in props layers
std::vector<std::string> CheckWarps();    // connections.txt: maps exist, points inside their rectangle
std::vector<std::string> CheckDisplay();  // display.json
// All of the above (loads items.json first).
std::vector<std::string> CheckAll();

// ---- --schema: JSON Schemas generated from the registered rules ----

nlohmann::json NpcsSchema(const Rules& rules);
nlohmann::json TriggersSchema(const Rules& rules);

// ---- --story-report: where each flag, clue and item is set and read ----

std::string StoryReport(const Rules& rules);

// ---- --map-text: a map as text, with a legend ----

// "" and an error in `error` if the map doesn't exist.
std::string MapText(const std::string& mapName, std::string& error);

}  // namespace ContentTools
