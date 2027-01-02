#pragma once
// Triggers (Resources/data/triggers.json): run effects when an event happens.
//
//   { "triggers": [
//       { "id": "breakfast", "on": "MapEntered", "map": "PlayerHouse",
//         "if": [conditions], "then": [effects], "once": true } ] }
//
// "on" is an event type registered in Rules; any other key except id/if/then/
// once must be one of that event's fields, of its described type ("npc" a whole
// number, "map" text), and matches it exactly. A trigger with
// "once" fires only the first time; which ones have fired is saved, so this is
// a game module ("triggers" section of the save).
#include "GameContext.hpp"
#include "Rules.hpp"
#include <functional>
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
    bool ends = false;   // its effects ask for an ending: loading a save doesn't fire it
    size_t at = 0;   // its place in the file's list
};

class Triggers : public GameModule {
public:
    // Replaces the triggers with those in `file`; problems go to `errors`
    // ("triggers.json: trigger \"x\": ..."), and broken triggers are left out.
    void Define(const nlohmann::json& file, const Rules& rules, std::vector<std::string>& errors,
                const std::string& fileName = "triggers.json");
    const std::vector<Trigger>& All() const { return m_Triggers; }
    // The places in `file`'s list of the triggers Define keeps: what the tools that read the file
    // themselves go through, so that they never count one the game leaves out.
    static std::vector<size_t> Kept(const nlohmann::json& file, const Rules& rules);

    // Runs, in file order, every trigger that matches `event` and whose
    // conditions hold. Returns how many fired.
    int Handle(const GameEvent& event, GameContext& game, const Rules& rules, EffectResult& out);

    // The same for the oldest event waiting in `game`, which is then taken away. But only up to the
    // trigger after which `opened` says that an effect asked for a conversation, a shop or a screen:
    // the triggers after that one wait with the event for the next call. There must be an event.
    void HandleNext(GameContext& game, const Rules& rules, EffectResult& out, const std::function<bool()>& opened);

    bool HasFired(const std::string& id) const { return m_Fired.count(id) > 0; }

    // GameModule: the ids of "once" triggers that have fired.
    std::string SaveKey() const override { return "triggers"; }
    nlohmann::json Save() const override;
    void Load(const nlohmann::json& data) override;
    void Reset() override { m_Fired.clear(); }

private:
    bool Fire(const Trigger& trigger, const GameEvent& event, GameContext& game, const Rules& rules, EffectResult& out);

    std::vector<Trigger> m_Triggers;
    std::set<std::string> m_Fired;
};
