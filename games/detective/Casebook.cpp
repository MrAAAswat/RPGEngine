#include "Casebook.hpp"

#include <algorithm>

using json = nlohmann::json;

void Casebook::Define(const json& file, std::vector<std::string>& errors) {
    m_Defined.clear();
    m_HasDefinitions = true;
    if (!file.is_object() || !file.contains("clues") || !file["clues"].is_array()) {
        errors.push_back("clues.json: missing the top-level \"clues\" array");
        return;
    }
    for (size_t i = 0; i < file["clues"].size(); ++i) {
        const json& c = file["clues"][i];
        std::string where = "clues.json: clues[" + std::to_string(i) + "]";
        ClueInfo info;
        bool ok = c.is_object();
        for (const auto& [key, to] : {std::pair<const char*, std::string*>{"id", &info.id}, {"name", &info.name}, {"description", &info.description}}) {
            if (ok && c.contains(key) && c[key].is_string() && !c[key].get<std::string>().empty()) {
                *to = c[key].get<std::string>();
                if (to == &info.id) where = "clues.json: clue \"" + info.id + "\"";
                continue;
            }
            errors.push_back(where + ": needs \"" + key + "\"");
            ok = false;
            break;
        }
        if (!ok) continue;
        if (std::any_of(m_Defined.begin(), m_Defined.end(), [&](const ClueInfo& d) { return d.id == info.id; })) {
            errors.push_back(where + ": the id is used twice");
            continue;
        }
        m_Defined.push_back(std::move(info));
    }
}

bool Casebook::Known(const std::string& clue) const {
    return !m_HasDefinitions || std::any_of(m_Defined.begin(), m_Defined.end(), [&](const ClueInfo& d) { return d.id == clue; });
}

ClueInfo Casebook::Info(const std::string& clue) const {
    for (const auto& d : m_Defined)
        if (d.id == clue) return d;
    return {clue, clue, ""};
}

bool Casebook::Add(const std::string& clue) {
    if (Has(clue)) return false;
    m_Clues.push_back(clue);
    return true;
}

bool Casebook::Has(const std::string& clue) const {
    return std::find(m_Clues.begin(), m_Clues.end(), clue) != m_Clues.end();
}

json Casebook::StateKey() const {
    std::vector<std::string> clues = m_Clues;
    std::sort(clues.begin(), clues.end());
    return {{"clues", clues}};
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
    const auto check = [&casebook](const json& a) -> std::string {
        if (const std::string p = RuleArgs::CheckName(a); !p.empty()) return p;
        return casebook.Known(a.get<std::string>()) ? "" : "no clue " + a.dump() + " in clues.json";
    };
    rules.AddCondition(
        "has_clue", [&casebook](const GameContext&, const json& a) { return casebook.Has(a.get<std::string>()); },
        check);
    rules.AddEffect(
        "add_clue",
        [&casebook](GameContext& game, const json& a, EffectResult&) {
            const std::string clue = a.get<std::string>();
            if (casebook.Add(clue)) game.Emit({"ClueAdded", {{"clue", clue}}});
        },
        check);
    rules.DescribeEvent("ClueAdded", "a clue goes into the casebook", {ArgSpec::Name("clue").Key("clue")});
    rules.Describe("has_clue", {"true if the clue is in the casebook", "\"clue_id\"", "clue", KindInfo::Use::READS, ArgSpec::Name("clue")});
    rules.Describe("add_clue", {"adds a clue to the casebook (once)", "\"clue_id\"", "clue", KindInfo::Use::SETS, ArgSpec::Name("clue")});
    rules.AddNames("clue", [&casebook] {
        std::vector<std::string> ids;
        for (const auto& clue : casebook.All()) ids.push_back(clue.id);
        return ids;
    });
}
