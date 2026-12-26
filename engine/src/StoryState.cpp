#include "StoryState.hpp"

#include "GameFlags.hpp"

StoryState::StoryState(const Rules& rules, std::set<std::string> flags) : m_Rules(rules), m_Flags(std::move(flags)) {}

bool StoryState::Holds(const nlohmann::json& conditions) const {
    if (conditions.is_null()) return true;   // none written
    std::vector<std::string> errors;
    const Conditions parsed = m_Rules.ParseConditions(conditions, "story state", errors);
    if (!errors.empty()) return false;
    // Flags still live in GameFlags (GameContext.hpp): this moment's go in, and the old ones back after.
    auto saved = std::move(GameFlags::Flags);
    GameFlags::Flags.clear();
    for (const auto& f : m_Flags) GameFlags::Flags[f] = true;
    const bool holds = m_Rules.Holds(parsed, m_Game);
    GameFlags::Flags = std::move(saved);
    return holds;
}

std::string StoryState::Label() const {
    if (m_Flags.empty()) return "at the start";
    std::string out;
    for (const auto& f : m_Flags) out += (out.empty() ? "" : ", ") + f;
    return out;
}
