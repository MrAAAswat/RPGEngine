#pragma once
// Detective game: the clues the player has found, in the order found. A game
// module (saved in the "casebook" section) that adds its own rules:
//   condition  has_clue: CLUE
//   effect     add_clue: CLUE     (emits ClueAdded{clue} the first time)
//   event      ClueAdded{clue}
// The clues are defined in Resources/data/clues.json:
//   { "clues": [ { "id": "torn_letter", "name": "A torn letter", "description": "..." } ] }
#include "GameContext.hpp"
#include "Rules.hpp"
#include <string>
#include <vector>

struct ClueInfo {
    std::string id, name, description;
};

class Casebook : public GameModule {
public:
    // Reads clues.json; from then on only its clues are known. Problems go to
    // `errors` ("clues.json: clue \"x\": ...").
    void Define(const nlohmann::json& file, std::vector<std::string>& errors);
    const std::vector<ClueInfo>& All() const { return m_Defined; }
    // True for every id until Define.
    bool Known(const std::string& clue) const;
    // Its entry in clues.json; its id as the name if it has none (an old save).
    ClueInfo Info(const std::string& clue) const;

    // Adds `clue` at the end; false (and nothing changes) if it is already there.
    bool Add(const std::string& clue);
    bool Has(const std::string& clue) const;
    const std::vector<std::string>& Clues() const { return m_Clues; }

    std::string SaveKey() const override { return "casebook"; }
    nlohmann::json Save() const override { return {{"clues", m_Clues}}; }
    // The clues without the order they were found in: rules only ask which ones.
    nlohmann::json StateKey() const override;
    void Load(const nlohmann::json& data) override;
    void Reset() override { m_Clues.clear(); }

private:
    std::vector<std::string> m_Clues;
    std::vector<ClueInfo> m_Defined;
    bool m_HasDefinitions = false;
};

void RegisterCasebookRules(Rules& rules, Casebook& casebook);
