#include "Dialogue.hpp"

#include "Util/Logger.hpp"

#include <algorithm>

using json = nlohmann::json;

namespace {

bool IsText(const json& j) { return j.is_string() && !j.get<std::string>().empty(); }

std::string Quoted(const std::string& s) { return "\"" + s + "\""; }

void OnlyKeys(const json& j, std::initializer_list<const char*> keys, const std::string& where,
              std::vector<std::string>& errors) {
    std::string known;
    for (const char* k : keys) known += (known.empty() ? "" : ", ") + std::string(k);
    for (const auto& [key, value] : j.items())
        if (std::find(keys.begin(), keys.end(), key) == keys.end())
            errors.push_back(where + ": unexpected " + Quoted(key) + " (" + known + ")");
}

// The node named at j[key]; "" if there is none or it doesn't exist.
std::string NodeAt(const json& j, const char* key, const json& nodes, const std::string& where,
                   std::vector<std::string>& errors) {
    if (!j.contains(key)) return "";
    if (!IsText(j[key]) || !nodes.contains(j[key].get<std::string>())) {
        errors.push_back(where + ": " + key + ": no node " + j[key].dump() + " in this dialogue");
        return "";
    }
    return j[key].get<std::string>();
}

DialogueNode ParseNode(const json& j, const json& nodes, const Rules& rules, const Presentables& presentables,
                       const std::string& where, std::vector<std::string>& errors) {
    DialogueNode node;
    if (!j.is_object()) {
        errors.push_back(where + ": expected an object");
        return node;
    }
    OnlyKeys(j, {"lines", "then", "choices", "present", "goto"}, where, errors);
    if (j.contains("lines")) {
        const json lines = j["lines"].is_string() ? json::array({j["lines"]}) : j["lines"];
        if (!lines.is_array() || !std::all_of(lines.begin(), lines.end(), IsText))
            errors.push_back(where + ": lines: expected a line or a list of lines");
        else
            node.lines = lines.get<std::vector<std::string>>();
    }
    if (j.contains("then")) node.then = rules.ParseEffects(j["then"], where + ": then", errors);
    node.next = NodeAt(j, "goto", nodes, where, errors);

    if (j.contains("choices")) {
        if (!j["choices"].is_array() || j["choices"].empty()) errors.push_back(where + ": choices: expected a list");
        else
            for (size_t i = 0; i < j["choices"].size(); ++i) {
                const json& c = j["choices"][i];
                const std::string here = where + ": choices[" + std::to_string(i) + "]";
                if (!c.is_object() || !c.contains("text") || !IsText(c["text"])) {
                    errors.push_back(here + ": needs \"text\"");
                    continue;
                }
                OnlyKeys(c, {"text", "if", "then", "goto"}, here, errors);
                DialogueChoice choice;
                choice.text = c["text"].get<std::string>();
                if (c.contains("if")) choice.when = rules.ParseConditions(c["if"], here + ".if", errors);
                if (c.contains("then")) choice.then = rules.ParseEffects(c["then"], here + ".then", errors);
                choice.next = NodeAt(c, "goto", nodes, here, errors);
                node.choices.push_back(std::move(choice));
            }
    }
    if (j.contains("present")) {
        const json& p = j["present"];
        const std::string here = where + ": present";
        if (!presentables.list) errors.push_back(here + ": this game has nothing to show");
        else if (!p.is_object() || !p.contains("default")) errors.push_back(here + ": needs a \"default\" node");
        else
            for (const auto& [thing, target] : p.items()) {
                if (thing != "default" && presentables.exists && !presentables.exists(thing))
                    errors.push_back(here + ": there is no " + Quoted(thing) + " to show");
                const std::string to = NodeAt(p, thing.c_str(), nodes, here, errors);
                if (!to.empty()) node.present[thing] = to;
            }
    }
    return node;
}

// Nodes that no start, choice, present or goto leads to.
std::vector<std::string> Unreached(const DialogueTree& tree) {
    std::set<std::string> seen;
    std::vector<std::string> todo;
    for (const auto& s : tree.start) todo.push_back(s.node);
    while (!todo.empty()) {
        const std::string name = todo.back();
        todo.pop_back();
        const auto it = tree.nodes.find(name);
        if (it == tree.nodes.end() || !seen.insert(name).second) continue;
        todo.push_back(it->second.next);
        for (const auto& c : it->second.choices) todo.push_back(c.next);
        for (const auto& [thing, to] : it->second.present) todo.push_back(to);
    }
    std::vector<std::string> out;
    for (const auto& [name, node] : tree.nodes)
        if (!seen.count(name)) out.push_back(name);
    return out;
}

}  // namespace

// ---- Library ----

void DialogueLibrary::ReadIds(const json& file) {
    m_Ids.clear();
    if (!file.is_object() || !file.contains("dialogues") || !file["dialogues"].is_array()) return;
    for (const auto& d : file["dialogues"])
        if (d.is_object() && d.contains("id") && IsText(d["id"])) m_Ids.insert(d["id"].get<std::string>());
}

const DialogueTree* DialogueLibrary::Find(const std::string& id) const {
    const auto it = m_Trees.find(id);
    return it == m_Trees.end() ? nullptr : &it->second;
}

void DialogueLibrary::Define(const json& file, const Rules& rules, std::vector<std::string>& errors,
                             const std::string& fileName) {
    m_Trees.clear();
    ReadIds(file);
    if (!file.is_object() || !file.contains("dialogues") || !file["dialogues"].is_array()) {
        errors.push_back(fileName + ": missing the top-level \"dialogues\" array");
        return;
    }
    for (size_t i = 0; i < file["dialogues"].size(); ++i) {
        const json& d = file["dialogues"][i];
        std::string where = fileName + ": dialogues[" + std::to_string(i) + "]";
        if (!d.is_object() || !d.contains("id") || !IsText(d["id"])) {
            errors.push_back(where + ": needs an \"id\"");
            continue;
        }
        DialogueTree tree;
        tree.id = d["id"].get<std::string>();
        where = fileName + ": dialogue " + Quoted(tree.id);
        if (m_Trees.count(tree.id)) {
            errors.push_back(where + ": the id is used twice");
            continue;
        }
        OnlyKeys(d, {"id", "start", "nodes"}, where, errors);
        if (!d.contains("nodes") || !d["nodes"].is_object() || d["nodes"].empty()) {
            errors.push_back(where + ": needs \"nodes\"");
            continue;
        }
        const json& nodes = d["nodes"];
        for (const auto& [name, node] : nodes.items())
            tree.nodes[name] = ParseNode(node, nodes, rules, m_Presentables, where + ": node " + Quoted(name), errors);

        if (!d.contains("start")) {
            errors.push_back(where + ": needs \"start\": a node, or a list of {\"if\": [...], \"node\": NODE}");
        } else if (d["start"].is_array()) {
            for (size_t s = 0; s < d["start"].size(); ++s) {
                const json& e = d["start"][s];
                const std::string here = where + ": start[" + std::to_string(s) + "]";
                if (!e.is_object() || !e.contains("node")) {
                    errors.push_back(here + ": expected {\"if\": [...], \"node\": NODE}");
                    continue;
                }
                OnlyKeys(e, {"if", "node"}, here, errors);
                DialogueStart start;
                if (e.contains("if")) start.when = rules.ParseConditions(e["if"], here + ".if", errors);
                start.node = NodeAt(e, "node", nodes, here, errors);
                if (!start.node.empty()) tree.start.push_back(std::move(start));
            }
        } else if (const std::string node = NodeAt(d, "start", nodes, where, errors); !node.empty()) {
            tree.start.push_back({{}, node});
        }
        for (const auto& name : Unreached(tree))
            errors.push_back(where + ": node " + Quoted(name) + ": nothing leads to it");
        m_Trees[tree.id] = std::move(tree);
    }
}

void RegisterDialogueRules(Rules& rules, const DialogueLibrary& library, ActionScreen& screen) {
    rules.AddEffect(
        "start_dialogue",
        [&screen](GameContext&, const json& a, EffectResult&) { screen.StartDialogue(a.get<std::string>()); },
        [&library](const json& a) -> std::string {
            if (const std::string p = RuleArgs::CheckName(a); !p.empty()) return p;
            const std::string id = a.get<std::string>();
            return library.Has(id) ? "" : "no dialogue " + Quoted(id) + " in dialogues.json";
        });
    rules.Describe("start_dialogue", {"opens a dialogue from dialogues.json, after any `say` lines", "\"dialogue_id\"", "",
                                      KindInfo::Use::NONE, ArgSpec::Name("dialogue")});
    rules.AddNames("dialogue", [&library] { return library.Ids(); });
}

// ---- Runner ----

bool DialogueRunner::Start(const std::vector<std::string>& lines) {
    Stop();
    m_Lines = lines;
    m_Active = !lines.empty();
    return m_Active;
}

bool DialogueRunner::Start(const DialogueTree& tree, const std::vector<std::string>& before) {
    Stop();
    m_Active = true;
    m_Tree = &tree;
    m_TreeId = tree.id;
    std::string node;
    for (const auto& s : tree.start)
        if (m_Rules.Holds(s.when, m_Game)) {
            node = s.node;
            break;
        }
    Follow(node, before);
    return m_Active;
}

void DialogueRunner::Stop() {
    m_Active = false;
    m_TreeId.clear();
    m_Tree = nullptr;
    m_Node = nullptr;
    m_NodeName.clear();
    m_Lines.clear();
    m_Index = 0;
    m_Hops = 0;
    m_Options.clear();
    m_Choices.clear();
    m_Things.clear();
    m_Presenting = false;
}

std::string DialogueRunner::Line() const { return m_Index < m_Lines.size() ? m_Lines[m_Index] : ""; }

std::string DialogueRunner::Where() const {
    return m_TreeId + "/" + m_NodeName + "#" + std::to_string(m_Index) + (m_RanThen ? "+then" : "") + (m_Presenting ? "+showing" : "");
}

void DialogueRunner::Enter(const std::string& name, std::vector<std::string> before) {
    m_Node = &m_Tree->nodes.at(name);
    m_NodeName = name;
    m_Lines = std::move(before);
    m_Lines.insert(m_Lines.end(), m_Node->lines.begin(), m_Node->lines.end());
    m_Index = 0;
    m_RanThen = false;
    if (++m_Hops > 100) {
        LOG_ERROR("Dialogue \"{}\": node \"{}\" goes round without saying anything; stopped", m_TreeId, name);
        m_Active = false;
        return;
    }
    Settle();
}

void DialogueRunner::Follow(const std::string& next, std::vector<std::string> before) {
    m_Options.clear();
    m_Choices.clear();
    m_Presenting = false;
    if (!next.empty()) {
        Enter(next, std::move(before));
        return;
    }
    m_Node = nullptr;   // the end, after any last lines
    m_NodeName.clear();
    m_Lines = std::move(before);
    m_Index = 0;
    m_Active = !m_Lines.empty();
}

void DialogueRunner::RunThen() {
    m_RanThen = true;
    EffectResult said;
    m_Rules.Run(m_Node->then, m_Game, said);
    m_Lines.insert(m_Lines.end(), said.dialogue.begin(), said.dialogue.end());
}

void DialogueRunner::Settle() {
    if (!m_Node || !OnLastLine()) return;
    const bool asks = !m_Node->choices.empty() || !m_Node->present.empty();
    if (!asks && !m_Lines.empty()) return;   // the last line is read first
    if (!m_RanThen) {
        RunThen();
        if (!OnLastLine()) return;
    }
    if (asks) OfferChoices();
    if (m_Options.empty() && m_Lines.empty()) Follow(m_Node->next);
}

void DialogueRunner::OfferChoices() {
    m_Options.clear();
    m_Choices.clear();
    m_Things.clear();
    m_Presenting = false;
    for (const auto& c : m_Node->choices)
        if (m_Rules.Holds(c.when, m_Game)) {
            m_Options.push_back(c.text);
            m_Choices.push_back(&c);
        }
    const Presentables& p = m_Library.Presentable();
    if (!m_Node->present.empty() && p.list && !p.list(m_Game).empty()) {
        // Last but one, so that the way out stays at the bottom.
        const size_t at = m_Options.empty() ? 0 : m_Options.size() - 1;
        m_Options.insert(m_Options.begin() + static_cast<std::ptrdiff_t>(at), p.prompt);
        m_Choices.insert(m_Choices.begin() + static_cast<std::ptrdiff_t>(at), nullptr);
    }
}

void DialogueRunner::Advance() {
    if (!m_Active || !m_Options.empty()) return;
    m_Hops = 0;
    if (m_Node && OnLastLine() && !m_RanThen) RunThen();
    if (!OnLastLine()) {
        ++m_Index;
        Settle();
        return;
    }
    Follow(m_Node ? m_Node->next : "");
}

std::string DialogueRunner::ShowLeadsTo(size_t option) const {
    if (!m_Presenting || !m_Node || option >= m_Things.size()) return "";
    const auto it = m_Node->present.find(m_Things[option]);
    if (it != m_Node->present.end()) return it->second;
    const auto other = m_Node->present.find("default");
    return other != m_Node->present.end() ? other->second : "";
}

void DialogueRunner::Choose(size_t option) {
    if (!m_Active || option >= m_Options.size()) return;
    m_Hops = 0;
    if (m_Presenting) {
        if (option >= m_Things.size()) {   // never mind
            OfferChoices();
            return;
        }
        const auto it = m_Node->present.find(m_Things[option]);
        Follow(it != m_Node->present.end() ? it->second : m_Node->present.at("default"));
        return;
    }
    if (const DialogueChoice* choice = m_Choices[option]) {
        EffectResult said;
        m_Rules.Run(choice->then, m_Game, said);
        Follow(choice->next, said.dialogue);
        return;
    }
    m_Presenting = true;
    m_Options.clear();
    m_Things.clear();
    for (const auto& [id, name] : m_Library.Presentable().list(m_Game)) {
        m_Things.push_back(id);
        m_Options.push_back(name);
    }
    m_Options.push_back(m_Library.Presentable().back);
}
