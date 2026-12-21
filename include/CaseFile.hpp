#pragma once
// Detective game: the case (Resources/data/case.json) and how it was judged.
//
//   { "title": "The Finals",
//     "suspects": [ { "id": "porter", "name": "The porter", "description": "...", "if": [conditions] } ],
//     "culprit": "porter",
//     "proof": ["torn_letter", "wet_coat"],      all of them have to be among the clues shown
//     "maxClues": 3,
//     "endings": { "solved": { "title": "...", "lines": ["..."] },
//                  "weak":   { ..., "goOn": true },     the right one, but not proved
//                  "wrong":  { ... } } }
//
// A suspect with "if" can be accused only while it holds. An ending with
// "goOn" sends the player back into the game; the others end it.
//   condition  case_outcome: "solved" | "weak" | "wrong"   (the last accusation)
//   event      Accused{suspect, outcome}
#include "Casebook.hpp"
#include "GameContext.hpp"
#include "Rules.hpp"

#include <map>
#include <string>
#include <vector>

struct Suspect {
    std::string id, name, description;
    Conditions when;
};

struct Ending {
    std::string title;
    std::vector<std::string> lines;
    bool goOn = false;
};

struct CaseDefinition {
    std::string title;
    std::vector<Suspect> suspects;
    std::string culprit;
    std::vector<std::string> proof;
    int maxClues = 3;
    std::map<std::string, Ending> endings;   // by outcome
};

namespace CaseEvaluator {
// "wrong" (not the culprit), "weak" (the culprit, but some proof is missing) or "solved".
std::string Evaluate(const CaseDefinition& definition, const std::string& suspect, const std::vector<std::string>& clues);
}

// Reads case.json; problems go to `errors` ("case.json: suspects[0]: ...").
CaseDefinition ParseCase(const nlohmann::json& file, const Rules& rules, const Casebook& casebook, std::vector<std::string>& errors);

class CaseFile : public GameModule {
public:
    void Define(CaseDefinition definition) { m_Definition = std::move(definition); }
    const CaseDefinition& Definition() const { return m_Definition; }
    // The suspects that can be accused now, in the order of the file.
    std::vector<const Suspect*> Suspects(const Rules& rules, const GameContext& game) const;
    // Judges an accusation, remembers the outcome and emits Accused.
    const Ending& Accuse(GameContext& game, const std::string& suspect, const std::vector<std::string>& clues);
    const std::string& Outcome() const { return m_Outcome; }   // "" before the first accusation

    std::string SaveKey() const override { return "case"; }
    nlohmann::json Save() const override { return {{"outcome", m_Outcome}}; }
    void Load(const nlohmann::json& data) override { m_Outcome = data.at("outcome").get<std::string>(); }
    void Reset() override { m_Outcome.clear(); }

private:
    CaseDefinition m_Definition;
    std::string m_Outcome;
};

void RegisterCaseRules(Rules& rules, CaseFile& caseFile);
