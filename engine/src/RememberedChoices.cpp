#include "RememberedChoices.hpp"

#include "ContentTools.hpp"
#include "JsonEdit.hpp"
#include "RuleForm.hpp"

#include <algorithm>
#include <set>

using json = nlohmann::json;
using ordered_json = nlohmann::ordered_json;

namespace RememberedChoices {

namespace {

using StoryEditor::Detail::Read;
using StoryEditor::Detail::Refused;

std::string Quoted(const std::string& s) { return "\"" + s + "\""; }

ordered_json AsList(const ordered_json& steps) {
    return steps.is_array() ? steps : steps.is_null() ? ordered_json::array() : ordered_json::array({steps});
}
ordered_json Steps(const ordered_json& j) { return j.is_object() && j.contains("then") ? AsList(j["then"]) : ordered_json::array(); }

// The flags effects set: at the top of an answer's "then", or anywhere inside (an "if", a node's).
void Collect(const ordered_json& steps, bool own, const std::string& node, std::vector<Memory>& out) {
    for (const auto& step : AsList(steps)) {
        if (!step.is_object()) continue;
        for (const auto& [kind, arg] : step.items()) {
            if (kind == "set_flag") {
                for (const auto& flag : ArgValue::List(arg))
                    if (!flag.empty() && std::none_of(out.begin(), out.end(), [&f = flag](const Memory& m) { return m.flag == f; }))
                        out.push_back({flag, node, own && step.size() == 1});
            } else if (kind == "then" || kind == "else") {
                Collect(arg, false, node, out);
            }
        }
    }
}

const ordered_json* NodeIn(const ordered_json& tree, const std::string& node) {
    if (!tree.is_object() || !tree.contains("nodes") || !tree["nodes"].is_object() || !tree["nodes"].contains(node)) return nullptr;
    const ordered_json& n = tree["nodes"][node];
    return n.is_object() ? &n : nullptr;
}
ordered_json Answers(const ordered_json& tree, const std::string& node) {
    const ordered_json* n = NodeIn(tree, node);
    return n && n->contains("choices") && (*n)["choices"].is_array() ? (*n)["choices"] : ordered_json::array();
}

// Every flag an answer sets, its own first, up to the next question.
std::vector<Memory> SetBy(const ordered_json& tree, const std::string& node, const ordered_json& answer) {
    std::vector<Memory> out;
    Collect(Steps(answer), true, "", out);
    std::set<std::string> seen = {node};
    const auto filled = [](const ordered_json& n, const char* field) { return n.contains(field) && n[field].is_structured() && !n[field].empty(); };
    const auto next = [](const ordered_json& j) { return j.is_object() && j.contains("goto") && j["goto"].is_string() ? j["goto"].get<std::string>() : ""; };
    for (std::string at = next(answer); !at.empty() && seen.insert(at).second;) {
        const ordered_json* n = NodeIn(tree, at);
        if (!n) break;
        Collect(Steps(*n), false, at, out);
        if (filled(*n, "choices") || filled(*n, "present")) break;
        at = next(*n);
    }
    return out;
}

// What an edit works on: dialogues.json's text, and the question in it.
struct Question {
    std::string path, before, text;
    std::string tree, node;
    std::string error;
    ordered_json Tree() const {
        const ordered_json file = ordered_json::parse(text, nullptr, false);
        for (const auto& t : file["dialogues"])
            if (t.is_object() && t.contains("id") && t["id"] == tree) return t;
        return nullptr;
    }
    // The pointer to an answer of it.
    std::string At(size_t answer) const {
        const ordered_json file = ordered_json::parse(text, nullptr, false);
        size_t i = 0;
        for (const auto& t : file["dialogues"]) {
            if (t.is_object() && t.contains("id") && t["id"] == tree) break;
            ++i;
        }
        return StoryRef{"", "", "/dialogues"}.Child(i).Child("nodes").Child(node).Child("choices").Child(answer).pointer;
    }
};

Question Find(const std::string& root, const std::string& tree, const std::string& node, size_t choice) {
    Question q;
    q.path = root + "/data/dialogues.json";
    q.tree = tree;
    q.node = node;
    if (!Read(q.path, q.before)) q.error = "can't read dialogues.json";
    q.text = q.before;
    const ordered_json file = ordered_json::parse(q.text, nullptr, false);
    if (!q.error.empty()) return q;
    if (!file.is_object() || !file.contains("dialogues") || !file["dialogues"].is_array()) q.error = "dialogues.json has no list of dialogues";
    else if (const ordered_json answers = Answers(q.Tree(), node); choice >= answers.size() || !answers[choice].is_object())
        q.error = "the conversation " + Quoted(tree) + " has no answer " + std::to_string(choice + 1) + " at " + Quoted(node);
    return q;
}

// Puts a step last among an answer's.
bool Put(Question& q, size_t answer, const ordered_json& step) {
    const ordered_json now = Answers(q.Tree(), q.node)[answer];
    const std::string at = q.At(answer);
    ordered_json steps = Steps(now);
    if (now.contains("then") && now["then"].is_array()) return JsonEdit::InsertItem(q.text, at + "/then", steps.size(), step, q.text, q.error);
    steps.push_back(step);
    return JsonEdit::SetMember(q.text, at, "then", steps, q.text, q.error);
}

// Takes `flag` out of an answer's steps of that kind (set_flag, clear_flag), those under no "if".
bool Drop(Question& q, size_t answer, const std::string& kind, const std::string& flag) {
    for (;;) {
        const ordered_json now = Answers(q.Tree(), q.node)[answer];
        const ordered_json steps = Steps(now);
        const std::string at = q.At(answer);
        size_t i = 0;
        std::vector<std::string> names;
        for (; i < steps.size(); ++i) {
            if (!steps[i].is_object() || steps[i].size() != 1 || !steps[i].contains(kind)) continue;
            names = ArgValue::List(steps[i][kind]);
            if (std::find(names.begin(), names.end(), flag) != names.end()) break;
        }
        if (i == steps.size()) return true;
        names.erase(std::remove(names.begin(), names.end(), flag), names.end());
        const std::string step = at + "/then" + (now["then"].is_array() ? "/" + std::to_string(i) : "");
        bool done = false;
        if (!names.empty()) done = JsonEdit::SetMember(q.text, step, kind, names.size() == 1 ? ordered_json(names[0]) : ordered_json(names), q.text, q.error);
        else if (steps.size() > 1) done = JsonEdit::RemoveItem(q.text, at + "/then", i, q.text, q.error);
        else done = JsonEdit::RemoveMember(q.text, at, "then", q.text, q.error);
        if (!done) return false;
    }
}

// The flags story.json marks as choices.
std::set<std::string> Marked(const std::string& story) {
    std::set<std::string> out;
    const json file = json::parse(story, nullptr, false);
    if (file.is_object() && file.contains("flags") && file["flags"].is_object())
        for (const auto& [name, entry] : file["flags"].items())
            if (entry.is_object() && entry.contains("choice") && entry["choice"] == true) out.insert(name);
    return out;
}

// Every remembered answer clears what the others remember.
bool ShutOut(Question& q, const std::set<std::string>& marked) {
    const ordered_json tree = q.Tree(), answers = Answers(tree, q.node);
    std::vector<std::set<std::string>> flags(answers.size());
    for (size_t i = 0; i < answers.size(); ++i)
        for (const auto& m : SetBy(tree, q.node, answers[i]))
            if (marked.count(m.flag)) flags[i].insert(m.flag);
    for (size_t i = 0; i < answers.size(); ++i) {
        if (flags[i].empty()) continue;
        std::set<std::string> cleared;
        for (const auto& step : Steps(answers[i]))
            if (step.is_object() && step.contains("clear_flag"))
                for (const auto& f : ArgValue::List(step["clear_flag"])) cleared.insert(f);
        for (size_t j = 0; j < answers.size(); ++j)
            for (const auto& f : flags[j])
                if (!flags[i].count(f) && cleared.insert(f).second && !Put(q, i, {{"clear_flag", f}})) return false;
    }
    return true;
}

// Words for the flag's entry: cut, if they are long, never inside a letter.
std::string Short(const std::string& words) {
    constexpr size_t LONGEST = 60;
    if (words.size() <= LONGEST) return words;
    size_t end = LONGEST;
    while (end > 0 && (static_cast<unsigned char>(words[end]) & 0xC0) == 0x80) --end;
    return words.substr(0, end) + "...";
}

// A name nothing has, and that the check doesn't take a flag that isn't listed for a typo of.
std::string FreeName(const StoryIndex& index, const json& listed, const std::string& words, const std::string& tree) {
    std::set<std::string> taken = index.Names("flag");
    std::vector<std::string> unlisted;
    for (const auto& name : taken)
        if (!listed.contains(name)) unlisted.push_back(name);
    for (const auto& [name, entry] : listed.items()) {
        taken.insert(name);
        if (entry.is_object() && entry.contains("was"))
            for (const auto& old : entry["was"])
                if (old.is_string()) taken.insert(old.get<std::string>());   // older saves' flags of that name are moved
    }
    const auto free = [&](const std::string& name) {
        return !taken.count(name) && index.BrokenNaming("flag", name).empty() &&
               std::all_of(unlisted.begin(), unlisted.end(), [&](const std::string& u) { return ContentTools::ClosestName(u, {name}, 2).empty(); });
    };
    const std::string base = "picked_" + StoryEditor::IdFrom(words, {}, "answer");
    if (free(base)) return base;
    std::string name = base + "_" + StoryEditor::IdFrom(tree, {}, "talk");
    for (int n = 2; !free(name); ++n) name = base + "_" + StoryEditor::IdFrom(tree, {}, "talk") + "_" + std::to_string(n);
    return name;
}

}  // namespace

std::vector<Memory> Of(const DialogueGraph& graph, const std::string& node, size_t choice) {
    const ordered_json answers = Answers(graph.written, node);
    if (choice >= answers.size()) return {};
    std::vector<Memory> out = SetBy(graph.written, node, answers[choice]);
    if (answers.size() < 2) return out;
    std::vector<std::vector<Memory>> all;
    for (const auto& a : answers) all.push_back(SetBy(graph.written, node, a));
    out.erase(std::remove_if(out.begin(), out.end(),
                             [&](const Memory& m) {
                                 return std::all_of(all.begin(), all.end(), [&](const std::vector<Memory>& one) {
                                     return std::any_of(one.begin(), one.end(), [&](const Memory& o) { return o.flag == m.flag; });
                                 });
                             }),
              out.end());
    return out;
}

std::vector<StoryIndex::Entry> Asking(const StoryIndex& index, const std::string& flag) {
    std::vector<StoryIndex::Entry> out;
    for (const auto& use : index.Of("flag", flag))
        if (use.use == StoryIndex::Use::READS) out.push_back(use);
    return out;
}

Edit Remember(const std::string& root, const StoryIndex& index, const std::string& tree, const std::string& node, size_t choice,
              std::string* flag) {
    Question q = Find(root, tree, node, choice);
    if (!q.error.empty()) return Refused(q.error);
    std::string story;
    if (!Read(root + "/data/story.json", story)) return Refused("can't read story.json");
    const json file = json::parse(story, nullptr, false);
    const json listed = file.is_object() && file.contains("flags") && file["flags"].is_object() ? file["flags"] : json::object();
    const ordered_json written = q.Tree(), answer = Answers(written, node)[choice];
    const std::string words = answer.contains("text") && answer["text"].is_string() ? answer["text"].get<std::string>() : "";
    const ordered_json& asks = *NodeIn(written, node);
    const auto lines = ArgValue::List(asks.contains("lines") ? asks["lines"] : ordered_json());
    const std::string name = FreeName(index, listed, words, tree);

    Edit edit = StoryEditor::SetFlag(root, name, "Answered " + Quoted(Short(words)) + (lines.empty() ? "" : " to " + Quoted(Short(lines.back()))), "");
    if (!edit.Ok()) return edit;
    std::string& after = edit.files[0].after;
    std::string error;
    if (!JsonEdit::SetMember(after, "/flags/" + name, "choice", true, after, error)) return Refused("story.json: " + error);
    if (!Put(q, choice, {{"set_flag", name}}) || !ShutOut(q, Marked(after))) return Refused("dialogues.json: " + q.error);
    edit.what = "the answer " + Quoted(words) + " is remembered (" + name + ")";
    edit.files.push_back({q.path, q.before, q.text});
    if (flag) *flag = name;
    return edit;
}

Edit Forget(const std::string& root, const StoryIndex& index, const std::string& tree, const std::string& node, size_t choice,
            const std::string& flag) {
    Question q = Find(root, tree, node, choice);
    if (!q.error.empty()) return Refused(q.error);
    std::string asking;
    for (const auto& use : Asking(index, flag)) asking += (asking.empty() ? "" : ", ") + use.label;
    if (!asking.empty()) return Refused("this asks about it: " + asking + ". Take that away first");
    if (const std::string broken = StoryEditor::Detail::BrokenNaming(index, "flag", flag); !broken.empty()) return Refused(broken);
    std::string story;
    if (!Read(root + "/data/story.json", story)) return Refused("can't read story.json");
    // Made for this, if it is marked; and something else may set or clear it too.
    const std::set<std::string> marked = Marked(story);
    const StoryRef here = StoryRef{"dialogue", tree, ""}.Child("nodes").Child(node).Child("choices");
    const auto uses = index.Of("flag", flag);
    const bool ours = marked.count(flag) && std::all_of(uses.begin(), uses.end(), [&](const StoryIndex::Entry& u) {
        return u.where.kind == here.kind && u.where.id == here.id && u.where.pointer.rfind(here.pointer + "/", 0) == 0;
    });

    bool done = Drop(q, choice, "set_flag", flag);
    const ordered_json left = q.Tree(), answers = Answers(left, node);
    std::vector<std::set<std::string>> remember(answers.size());   // what each answer still does, of those marked
    for (size_t i = 0; i < answers.size(); ++i)
        for (const auto& m : SetBy(left, node, answers[i]))
            if (marked.count(m.flag)) remember[i].insert(m.flag);
    const bool gone = std::none_of(remember.begin(), remember.end(), [&](const auto& flags) { return flags.count(flag) > 0; });
    for (size_t i = 0; i < answers.size() && done; ++i) {
        if (ours && gone) done = Drop(q, i, "clear_flag", flag);   // the others needn't clear it any more
        if (i == choice && marked.count(flag) && remember[i].empty())   // nor this one what they remember
            for (const auto& others : remember)
                for (const auto& f : others) done = done && Drop(q, i, "clear_flag", f);
    }
    if (!done) return Refused("dialogues.json: " + q.error);
    Edit edit = StoryEditor::Detail::One("the answer isn't remembered any more (" + flag + ")", q.path, q.before, q.text);
    if (!edit.Ok() || !ours || !gone) return edit;
    std::string after, error;
    if (!JsonEdit::RemoveMember(story, "/flags", flag, after, error)) return Refused("story.json: " + error);
    edit.files.push_back({root + "/data/story.json", story, after});
    return edit;
}

}  // namespace RememberedChoices
