#pragma once
// Triggers (Resources/data/triggers.json): run effects when an event happens.
//
//   { "triggers": [
//       { "id": "breakfast", "on": "MapEntered", "map": "PlayerHouse",
//         "if": [conditions], "then": [effects], "once": true } ] }
//
// "on" is an event type registered in Rules; any other key except id/if/then/
// once must be one of that event's fields and matches it exactly (numbers are
// compared as text, so "npc": 101 matches the NPC with id 101). A trigger with
// "once" fires only the first time; which ones have fired is saved, so this is
// a game module ("triggers" section of the save).
#include "GameContext.hpp"
#include "Rules.hpp"
#include <map>
#include <set>
#include <string>
#include <vector>

struct Trigger {
    std::string id;
    std::string on;
    std::map<std::string, std::string> match;
    Conditions when;
    Effects then;
    bool once = false;
};

class Triggers : public GameModule {
public:
    // Replaces the triggers with those in `file`; problems go to `errors`
    // ("triggers.json: trigger \"x\": ..."), and broken triggers are left out.
    void Define(const nlohmann::json& file, const Rules& rules, std::vector<std::string>& errors,
                const std::string& fileName = "triggers.json");
    const std::vector<Trigger>& All() const { return m_Triggers; }

    // Runs, in file order, every trigger that matches `event` and whose
    // conditions hold. Returns how many fired.
    int Handle(const GameEvent& event, GameContext& game, const Rules& rules, EffectResult& out);

    bool HasFired(const std::string& id) const { return m_Fired.count(id) > 0; }

    // GameModule: the ids of "once" triggers that have fired.
    std::string SaveKey() const override { return "triggers"; }
    nlohmann::json Save() const override;
    void Load(const nlohmann::json& data) override;
    void Reset() override { m_Fired.clear(); }

private:
    std::vector<Trigger> m_Triggers;
    std::set<std::string> m_Fired;
};
