#pragma once
// Detective game: the clues the player has found, in the order found. A game
// module (saved in the "casebook" section) that adds its own rules:
//   condition  has_clue: CLUE
//   effect     add_clue: CLUE     (emits ClueAdded{clue} the first time)
//   event      ClueAdded{clue}
// Clue ids aren't checked against a list yet (clues.json comes in phase 6).
#include "GameContext.hpp"
#include "Rules.hpp"
#include <string>
#include <vector>

class Casebook : public GameModule {
public:
    // Adds `clue` at the end; false (and nothing changes) if it is already there.
    bool Add(const std::string& clue);
    bool Has(const std::string& clue) const;
    const std::vector<std::string>& Clues() const { return m_Clues; }

    std::string SaveKey() const override { return "casebook"; }
    nlohmann::json Save() const override { return {{"clues", m_Clues}}; }
    void Load(const nlohmann::json& data) override;
    void Reset() override { m_Clues.clear(); }

private:
    std::vector<std::string> m_Clues;
};

void RegisterCasebookRules(Rules& rules, Casebook& casebook);
