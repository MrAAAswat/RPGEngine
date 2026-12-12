#include "Casebook.hpp"

#include <algorithm>

using json = nlohmann::json;

bool Casebook::Add(const std::string& clue) {
    if (Has(clue)) return false;
    m_Clues.push_back(clue);
    return true;
}

bool Casebook::Has(const std::string& clue) const {
    return std::find(m_Clues.begin(), m_Clues.end(), clue) != m_Clues.end();
}

void Casebook::Load(const json& data) {
    std::vector<std::string> clues;
    for (const auto& clue : data.at("clues")) {
        const std::string id = clue.get<std::string>();
        if (std::find(clues.begin(), clues.end(), id) == clues.end()) clues.push_back(id);
    }
    m_Clues = std::move(clues);
}

void RegisterCasebookRules(Rules& rules, Casebook& casebook) {
    rules.AddCondition(
        "has_clue", [&casebook](const GameContext&, const json& a) { return casebook.Has(a.get<std::string>()); },
        RuleArgs::CheckName);
    rules.AddEffect(
        "add_clue",
        [&casebook](GameContext& game, const json& a, EffectResult&) {
            const std::string clue = a.get<std::string>();
            if (casebook.Add(clue)) game.Emit({"ClueAdded", {{"clue", clue}}});
        },
        RuleArgs::CheckName);
    rules.AddEvent("ClueAdded", {"clue"});
    rules.Describe("has_clue", {"true if the clue is in the casebook", "\"clue_id\"", "clue", KindInfo::Use::READS});
    rules.Describe("add_clue", {"adds a clue to the casebook (once)", "\"clue_id\"", "clue", KindInfo::Use::SETS});
}
