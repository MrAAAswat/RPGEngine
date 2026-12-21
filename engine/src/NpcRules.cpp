#include "NpcRules.hpp"

using json = nlohmann::json;

namespace {
const char* const OLD_FIELDS[][2] = {
    {"action", "then"},       {"actionData", "then"},    {"itemCategory", "then"},
    {"shopItems", "then"},    {"flagToShow", "visibleIf"}, {"flagToHide", "visibleIf"},
    {"flagRequired", "then (an \"if\")"},
};
}

NpcRules ParseNpcRules(const json& npc, const Rules& rules, const std::string& where,
                       std::vector<std::string>& errors) {
    NpcRules out;
    for (const auto& field : OLD_FIELDS)
        if (npc.contains(field[0]))
            errors.push_back(where + ": \"" + field[0] + "\" was replaced by " + field[1]);

    if (npc.contains("visibleIf")) out.visibleIf = rules.ParseConditions(npc["visibleIf"], where + ": visibleIf", errors);
    if (npc.contains("looks")) {
        const std::string expected = "expected {\"if\": [...], \"texture\": \"Name\"}";
        if (!npc["looks"].is_array()) errors.push_back(where + ": looks: expected a list of {\"if\": [...], \"texture\": \"Name\"}");
        else
            for (size_t i = 0; i < npc["looks"].size(); ++i) {
                const json& look = npc["looks"][i];
                const std::string here = where + ": looks[" + std::to_string(i) + "]";
                if (!look.is_object() || !look.contains("texture") || !look["texture"].is_string() || look["texture"].get<std::string>().empty()) {
                    errors.push_back(here + ": " + expected);
                    continue;
                }
                NpcLook l;
                l.texture = look["texture"].get<std::string>();
                if (look.contains("if")) l.when = rules.ParseConditions(look["if"], here + ".if", errors);
                out.looks.push_back(std::move(l));
            }
    }
    if (npc.contains("then")) out.then = rules.ParseEffects(npc["then"], where + ": then", errors);

    if (!npc.contains("dialogue")) return out;
    const json& dialogue = npc["dialogue"];
    if (dialogue.is_string()) {   // checked as the effect that would open it
        if (!rules.ParseEffects({{"start_dialogue", dialogue}}, where + ": dialogue", errors).empty()) out.tree = dialogue.get<std::string>();
        return out;
    }
    if (!dialogue.is_array()) {
        errors.push_back(where + ": dialogue: expected a list of {\"if\": [...], \"lines\": [...]} or the id of a dialogue");
        return out;
    }
    for (size_t i = 0; i < dialogue.size(); ++i) {
        const json& entry = dialogue[i];
        const std::string here = where + ": dialogue[" + std::to_string(i) + "]";
        if (!entry.is_object() || !entry.contains("lines") || !entry["lines"].is_array()) {
            errors.push_back(here + ": expected {\"if\": [...], \"lines\": [...]}");
            continue;
        }
        NpcDialogueEntry e;
        bool ok = true;
        for (const auto& line : entry["lines"]) {
            if (!line.is_string()) {
                errors.push_back(here + ": lines must be strings, got " + line.dump());
                ok = false;
                break;
            }
            e.lines.push_back(line.get<std::string>());
        }
        for (const auto& [key, value] : entry.items())
            if (key != "if" && key != "lines") errors.push_back(here + ": unexpected \"" + key + "\" (if, lines)");
        if (entry.contains("if")) e.when = rules.ParseConditions(entry["if"], here + ".if", errors);
        if (ok) out.dialogue.push_back(std::move(e));
    }
    return out;
}

std::vector<std::string> CheckNpcs(const json& npcsFile, const Rules& rules, const std::string& fileName) {
    std::vector<std::string> errors;
    if (!npcsFile.is_object() || !npcsFile.contains("npcs") || !npcsFile["npcs"].is_array()) {
        errors.push_back(fileName + ": missing the top-level \"npcs\" array");
        return errors;
    }
    for (const auto& npc : npcsFile["npcs"]) {
        const std::string id = npc.is_object() && npc.contains("id") ? npc["id"].dump() : "?";
        ParseNpcRules(npc, rules, fileName + ": NPC " + id, errors);
    }
    return errors;
}

std::string LookNow(const NpcRules& npc, const Rules& rules, const GameContext& game) {
    for (const auto& look : npc.looks)
        if (rules.Holds(look.when, game)) return look.texture;
    return "";
}

NpcSpeech ChooseSpeech(const NpcRules& npc, const Rules& rules, const GameContext& game) {
    if (!npc.tree.empty()) return {npc.tree, {}};
    for (const auto& entry : npc.dialogue)
        if (rules.Holds(entry.when, game)) return {"", entry.lines};
    return {};
}
