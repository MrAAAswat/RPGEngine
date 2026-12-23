#include "CaseFile.hpp"

#include <algorithm>
#include <set>

using json = nlohmann::json;

namespace {

const char* const OUTCOMES[] = {"solved", "weak", "wrong"};

bool Text(const json& j, const char* key) { return j.is_object() && j.contains(key) && j[key].is_string() && !j[key].get<std::string>().empty(); }

template <class T> bool Contains(const std::vector<T>& list, const T& what) {
    return std::find(list.begin(), list.end(), what) != list.end();
}

}  // namespace

std::string CaseEvaluator::Evaluate(const CaseDefinition& definition, const std::string& suspect,
                                    const std::vector<std::string>& clues) {
    if (suspect != definition.culprit) return "wrong";
    for (const auto& needed : definition.proof)
        if (!Contains(clues, needed)) return "weak";
    return "solved";
}

CaseDefinition ParseCase(const json& file, const Rules& rules, const Casebook& casebook, std::vector<std::string>& errors) {
    CaseDefinition out;
    auto bad = [&](const std::string& what) { errors.push_back("case.json: " + what); };
    if (!file.is_object()) {
        bad("expected an object");
        return out;
    }
    if (Text(file, "title")) out.title = file["title"].get<std::string>();
    else bad("needs \"title\"");

    std::set<std::string> ids;
    if (!file.contains("suspects") || !file["suspects"].is_array() || file["suspects"].empty()) bad("needs \"suspects\"");
    else
        for (size_t i = 0; i < file["suspects"].size(); ++i) {
            const json& s = file["suspects"][i];
            const std::string where = "suspects[" + std::to_string(i) + "]";
            if (!Text(s, "id") || !Text(s, "name") || !Text(s, "description")) {
                bad(where + ": needs \"id\", \"name\" and \"description\"");
                continue;
            }
            Suspect suspect{s["id"].get<std::string>(), s["name"].get<std::string>(), s["description"].get<std::string>(), {}};
            if (!ids.insert(suspect.id).second) bad(where + ": the id \"" + suspect.id + "\" is used twice");
            if (s.contains("if")) suspect.when = rules.ParseConditions(s["if"], "case.json: " + where + ".if", errors);
            out.suspects.push_back(std::move(suspect));
        }

    if (Text(file, "culprit")) out.culprit = file["culprit"].get<std::string>();
    if (!ids.count(out.culprit)) bad("culprit: expected the id of a suspect");
    if (file.contains("maxClues")) {
        if (file["maxClues"].is_number_integer() && file["maxClues"].get<int>() > 0) out.maxClues = file["maxClues"].get<int>();
        else bad("maxClues: expected a whole number above 0");
    }
    if (!file.contains("proof") || !file["proof"].is_array() || file["proof"].empty()) bad("needs \"proof\": the clues that prove it");
    else
        for (const auto& clue : file["proof"]) {
            if (!clue.is_string() || !casebook.Known(clue.get<std::string>())) bad("proof: no clue " + clue.dump() + " in clues.json");
            else out.proof.push_back(clue.get<std::string>());
        }
    if (static_cast<int>(out.proof.size()) > out.maxClues)
        bad("proof: " + std::to_string(out.proof.size()) + " clues are needed, but only " + std::to_string(out.maxClues) + " can be shown");

    const json endings = file.value("endings", json::object());
    for (const char* outcome : OUTCOMES) {
        const std::string where = std::string("endings: ") + outcome;
        if (!endings.is_object() || !endings.contains(outcome) || !Text(endings[outcome], "title") ||
            !endings[outcome].contains("lines") || !endings[outcome]["lines"].is_array() || endings[outcome]["lines"].empty()) {
            bad(where + ": needs \"title\" and \"lines\"");
            continue;
        }
        const json& e = endings[outcome];
        Ending ending;
        ending.title = e["title"].get<std::string>();
        for (const auto& line : e["lines"]) {
            if (line.is_string()) ending.lines.push_back(line.get<std::string>());
            else bad(where + ": lines must be text");
        }
        if (e.contains("goOn")) {
            if (e["goOn"].is_boolean()) ending.goOn = e["goOn"].get<bool>();
            else bad(where + ": goOn must be true or false");
        }
        out.endings[outcome] = std::move(ending);
    }
    return out;
}

std::vector<const Suspect*> CaseFile::Suspects(const Rules& rules, const GameContext& game) const {
    std::vector<const Suspect*> out;
    for (const auto& s : m_Definition.suspects)
        if (rules.Holds(s.when, game)) out.push_back(&s);
    return out;
}

const Ending& CaseFile::Accuse(GameContext& game, const std::string& suspect, const std::vector<std::string>& clues) {
    m_Outcome = CaseEvaluator::Evaluate(m_Definition, suspect, clues);
    game.Emit({"Accused", {{"suspect", suspect}, {"outcome", m_Outcome}}});
    return m_Definition.endings[m_Outcome];
}

void RegisterCaseRules(Rules& rules, CaseFile& caseFile) {
    rules.AddCondition(
        "case_outcome", [&caseFile](const GameContext&, const json& a) { return caseFile.Outcome() == a.get<std::string>(); },
        [](const json& a) -> std::string {
            const bool ok = a.is_string() && std::find(std::begin(OUTCOMES), std::end(OUTCOMES), a.get<std::string>()) != std::end(OUTCOMES);
            return ok ? "" : "expected \"solved\", \"weak\" or \"wrong\", got " + a.dump();
        });
    const std::vector<std::string> outcomes(std::begin(OUTCOMES), std::end(OUTCOMES));
    rules.Describe("case_outcome", {"true if the last accusation ended like this", "\"solved\", \"weak\" or \"wrong\"", "",
                                    KindInfo::Use::NONE, ArgSpec::Enum(outcomes)});
    rules.DescribeEvent("Accused", "the player accuses a suspect",
                        {ArgSpec::Name("suspect").Key("suspect"), ArgSpec::Enum(outcomes).Key("outcome")});
    rules.AddNames("suspect", [&caseFile] {
        std::vector<std::string> ids;
        for (const auto& s : caseFile.Definition().suspects) ids.push_back(s.id);
        return ids;
    });
}
