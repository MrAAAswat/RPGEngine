#pragma once
// Lost Property's one rule: who holds which thing. Five things, four people;
// anybody can be given any of them, and what is left over is the clerk's.
// A game module (saved in the "lost_property" section) that adds:
//   condition  holds: {"item": THING, "person": PERSON}
//              has_something: PERSON     served: N   (at least N people hold something)
//   effect     hand_over: {"item": THING, "person": PERSON}   take_back: PERSON
//   event      HandedOver{item, person}
// Things and people are defined in Resources/data/lost.json; a thing is an
// item of items.json, so finding and carrying it is the engine's business.
#include "GameContext.hpp"
#include "Rules.hpp"

#include <map>
#include <string>
#include <vector>

struct LostThing {
    std::string item;                 // its name in items.json
    std::string look;                 // whoever holds it is drawn as <texture>_<look>
    std::string about;                // in the ledger
    std::vector<std::string> kept;    // the ending, if it is the one that is left
};

struct WaitingPerson {
    std::string id, name, texture;
    std::map<std::string, std::string> leaves;   // thing -> how they leave with it
    std::string away;                            // the thing with which they aren't on the train; "" = none
};

class LostProperty : public GameModule {
public:
    // Reads lost.json. Problems go to `errors` ("lost.json: person \"boy\": ...").
    void Define(const nlohmann::json& file, std::vector<std::string>& errors);
    const std::vector<LostThing>& Things() const { return m_Things; }
    const std::vector<WaitingPerson>& People() const { return m_People; }
    const LostThing* Thing(const std::string& item) const;
    const WaitingPerson* Person(const std::string& id) const;

    // What this person holds, or "".
    std::string HeldBy(const std::string& person) const;
    // Who holds it, or "".
    std::string HolderOf(const std::string& item) const;
    int Served() const { return static_cast<int>(m_Holders.size()); }
    // The thing nobody was given, once everybody has one; else nullptr.
    const LostThing* Left() const;

    // From the player's hands to theirs; what they held comes back. False (and
    // nothing changes) if the player doesn't have it.
    bool HandOver(GameContext& game, const std::string& item, const std::string& person);
    bool TakeBack(GameContext& game, const std::string& person);

    std::string SaveKey() const override { return "lost_property"; }
    nlohmann::json Save() const override { return {{"holders", m_Holders}}; }
    void Load(const nlohmann::json& data) override;
    void Reset() override { m_Holders.clear(); }

private:
    std::vector<LostThing> m_Things;
    std::vector<WaitingPerson> m_People;
    std::map<std::string, std::string> m_Holders;   // person -> thing
};

void RegisterLostPropertyRules(Rules& rules, LostProperty& lost);
