#include "DialogueEditor.hpp"

#include "JsonEdit.hpp"

#include <algorithm>
#include <cctype>
#include <set>

using json = nlohmann::json;
using ordered_json = nlohmann::ordered_json;

namespace {

std::string Quoted(const std::string& s) { return "\"" + s + "\""; }

std::string Token(const std::string& key) {   // a JSON pointer's token
    std::string out;
    for (char c : key) out += c == '~' ? "~0" : c == '/' ? "~1" : std::string(1, c);
    return out;
}

std::string Str(const ordered_json& j, const char* key) {
    return j.is_object() && j.contains(key) && j[key].is_string() ? j[key].get<std::string>() : "";
}

bool Filled(const ordered_json& j, const char* key) {
    if (!j.is_object() || !j.contains(key)) return false;
    const ordered_json& v = j[key];
    return !(v.is_null() || (v.is_array() && v.empty()) || (v.is_object() && v.empty()));
}

bool Empty(const ordered_json& v) {
    return v.is_null() || (v.is_array() && v.empty()) || (v.is_object() && v.empty()) ||
           (v.is_string() && v.get<std::string>().empty());
}

// Where a tree is in the file: its entry and its pointer ("/dialogues/3").
struct Located {
    ordered_json file;   // the whole file, as written
    ordered_json tree;
    std::string at;
    std::string error;
};

Located Locate(const std::string& text, const std::string& tree) {
    Located l;
    l.file = ordered_json::parse(text, nullptr, false);
    if (!l.file.is_object()) {
        l.error = "dialogues.json isn't valid JSON: fix it first";
        return l;
    }
    if (!l.file.contains("dialogues") || !l.file["dialogues"].is_array()) {
        l.error = "dialogues.json has no \"dialogues\" list";
        return l;
    }
    const auto& list = l.file["dialogues"];
    for (size_t i = 0; i < list.size(); ++i)
        if (Str(list[i], "id") == tree) {
            l.tree = list[i];
            l.at = "/dialogues/" + std::to_string(i);
            if (!l.tree.contains("nodes") || !l.tree["nodes"].is_object()) l.error = "dialogue " + Quoted(tree) + " has no \"nodes\"";
            return l;
        }
    l.error = "dialogues.json has no dialogue " + Quoted(tree);
    return l;
}

DialogueEditor::Result Refused(std::string why) {
    DialogueEditor::Result r;
    r.error = std::move(why);
    return r;
}

// A finished change: refused if nothing changed; warns of nodes it left unreached.
DialogueEditor::Result Done(const std::string& before, const std::string& after, const std::string& tree, std::string what) {
    if (before == after) return Refused(what + ": nothing to change");
    DialogueEditor::Result r;
    r.text = after;
    r.what = std::move(what);
    const auto was = DialogueGraph::Of(before, tree).Unreached();
    std::vector<std::string> now;
    for (const auto& n : DialogueGraph::Of(after, tree).Unreached())
        if (std::find(was.begin(), was.end(), n) == was.end()) now.push_back(n);
    for (size_t i = 0; i < now.size(); ++i) r.warning += (i ? ", " : "") + Quoted(now[i]);
    if (!now.empty())
        r.warning = "nothing leads to " + r.warning + " now: link " + (now.size() == 1 ? "it" : "them") +
                    " from a node, or take " + (now.size() == 1 ? "it" : "them") + " away";
    return r;
}

bool HasNode(const Located& l, const std::string& node) { return l.tree["nodes"].contains(node); }

// Whether `name` stands as a text anywhere in `j`.
bool Holds(const ordered_json& j, const std::string& name) {
    if (j.is_string()) return j.get<std::string>() == name;
    return j.is_structured() && std::any_of(j.begin(), j.end(), [&](const ordered_json& v) { return Holds(v, name); });
}

// Whether a field the game doesn't know ("gotoo") names it: an arrow nothing here can follow.
bool Misspelled(const ordered_json& j, std::initializer_list<const char*> known, const std::string& name) {
    if (!j.is_object()) return false;
    for (const auto& [key, value] : j.items())
        if (std::find(known.begin(), known.end(), key) == known.end() && Holds(value, name)) return true;
    return false;
}

// Why the node `name` can't be renamed or taken away now; "" if it can. `except`: a node not looked at.
std::string BrokenNaming(const Located& l, const std::string& tree, const std::string& name, const std::string& except = "") {
    const std::string why = " of " + Quoted(tree) + " is broken and still names " + Quoted(name) + "; mend it first";
    if (l.tree.contains("start") && l.tree["start"].is_array())
        for (const auto& s : l.tree["start"])
            if (Misspelled(s, {"if", "node"}, name)) return "the start" + why;
    for (const auto& [id, n] : l.tree["nodes"].items()) {
        if (id == except) continue;
        bool broken = Misspelled(n, {"lines", "then", "choices", "present", "goto"}, name);
        if (n.is_object() && n.contains("choices") && n["choices"].is_array())
            for (const auto& c : n["choices"]) broken = broken || Misspelled(c, {"text", "if", "then", "goto"}, name);
        if (broken) return "node " + Quoted(id) + why;
    }
    return "";
}

std::string NodeAt(const Located& l, const std::string& node) { return l.at + "/nodes/" + Token(node); }

// A target: "" or a node of the tree.
std::string BadTarget(const Located& l, const std::string& to) {
    if (to.empty() || HasNode(l, to)) return "";
    return "dialogue " + Quoted(Str(l.tree, "id")) + " has no node " + Quoted(to) + " to go to";
}

// Sets or (for an empty value) removes a member; text is changed in place.
bool Put(std::string& text, const std::string& object, const std::string& key, const ordered_json& value, bool has,
         std::string& error) {
    if (Empty(value)) return !has || JsonEdit::RemoveMember(text, object, key, text, error);
    return JsonEdit::SetMember(text, object, key, value, text, error);
}

// The tree's start as a list of entries ("start": "node" is one).
ordered_json StartList(const ordered_json& tree) {
    if (!tree.contains("start")) return ordered_json::array();
    const ordered_json& s = tree["start"];
    if (s.is_string()) return ordered_json::array({ordered_json{{"node", s}}});
    return s.is_array() ? s : ordered_json::array();
}

}  // namespace

// ---- The graph ----

DialogueGraph DialogueGraph::Of(const std::string& text, const std::string& tree) {
    DialogueGraph g;
    g.id = tree;
    const Located l = Locate(text, tree);
    if (!l.tree.is_object()) return g;
    g.found = true;
    g.written = l.tree;
    const ordered_json start = StartList(l.tree);
    for (size_t i = 0; i < start.size(); ++i) {
        const std::string to = Str(start[i], "node");
        const bool when = Filled(start[i], "if");
        g.startConditions = g.startConditions || when;
        if (!to.empty()) g.arrows.push_back({Arrow::Kind::START, "", to, "", when, i});
    }
    if (!l.tree.contains("nodes") || !l.tree["nodes"].is_object()) return g;
    for (const auto& [name, n] : l.tree["nodes"].items()) {
        Node node;
        node.name = name;
        if (n.is_object() && n.contains("lines")) {
            if (n["lines"].is_string()) node.lines.push_back(n["lines"].get<std::string>());
            for (size_t i = 0; n["lines"].is_array() && i < n["lines"].size(); ++i)
                if (n["lines"][i].is_string()) node.lines.push_back(n["lines"][i].get<std::string>());
        }
        node.then = Filled(n, "then");
        node.to = Str(n, "goto");
        if (!node.to.empty()) g.arrows.push_back({Arrow::Kind::GOTO, name, node.to, "", false, 0});
        if (n.is_object() && n.contains("choices") && n["choices"].is_array())
            for (size_t i = 0; i < n["choices"].size(); ++i) {
                const ordered_json& c = n["choices"][i];
                Choice choice{Str(c, "text"), Str(c, "goto"), Filled(c, "if"), Filled(c, "then")};
                if (!choice.to.empty()) g.arrows.push_back({Arrow::Kind::CHOICE, name, choice.to, choice.text, choice.when, i});
                else node.ends = true;
                node.choices.push_back(std::move(choice));
            }
        if (n.is_object() && n.contains("present") && n["present"].is_object())
            for (const auto& [thing, to] : n["present"].items()) {
                const std::string target = to.is_string() ? to.get<std::string>() : "";
                node.present.push_back({thing, target});
                if (!target.empty()) g.arrows.push_back({Arrow::Kind::PRESENT, name, target, thing, false, 0});
            }
        if (node.to.empty() && node.choices.empty() && node.present.empty()) node.ends = true;
        g.nodes.push_back(std::move(node));
    }
    // What the start leads to.
    std::set<std::string> seen;
    std::vector<std::string> todo;
    for (const auto& a : g.arrows)
        if (a.kind == Arrow::Kind::START) todo.push_back(a.to);
    while (!todo.empty()) {
        const std::string name = todo.back();
        todo.pop_back();
        if (!seen.insert(name).second) continue;
        for (const auto& a : g.arrows)
            if (a.kind != Arrow::Kind::START && a.from == name) todo.push_back(a.to);
    }
    for (auto& n : g.nodes) n.reached = seen.count(n.name) > 0;
    return g;
}

std::vector<std::string> DialogueGraph::Trees(const std::string& text) {
    std::vector<std::string> out;
    const ordered_json file = ordered_json::parse(text, nullptr, false);
    if (file.is_object() && file.contains("dialogues") && file["dialogues"].is_array())
        for (const auto& d : file["dialogues"])
            if (!Str(d, "id").empty()) out.push_back(Str(d, "id"));
    return out;
}

const DialogueGraph::Node* DialogueGraph::Find(const std::string& name) const {
    for (const auto& n : nodes)
        if (n.name == name) return &n;
    return nullptr;
}

std::vector<std::string> DialogueGraph::Unreached() const {
    std::vector<std::string> out;
    for (const auto& n : nodes)
        if (!n.reached) out.push_back(n.name);
    return out;
}

std::vector<std::string> DialogueGraph::LeadingTo(const std::string& name) const {
    std::vector<std::string> out;
    for (const auto& a : arrows) {
        if (a.to != name) continue;
        switch (a.kind) {
        case Arrow::Kind::START: out.push_back("the start"); break;
        case Arrow::Kind::GOTO: out.push_back(Quoted(a.from) + " after its lines"); break;
        case Arrow::Kind::CHOICE: out.push_back(Quoted(a.from) + ": the choice " + Quoted(a.label)); break;
        case Arrow::Kind::PRESENT:
            out.push_back(Quoted(a.from) + ": " + (a.label == "default" ? std::string("showing anything else") : "showing " + a.label));
            break;
        }
    }
    return out;
}

StoryGraph DialogueGraph::Blocks() const {
    StoryGraph g;
    g.lanes.push_back({"tree", id, true});
    StoryGraph::Node start;
    start.id = START;
    start.topic = "start";
    start.title = "start";
    start.lane = "tree";
    g.nodes.push_back(start);
    for (const auto& n : nodes) {
        StoryGraph::Node b;
        b.id = BlockId(n.name);
        b.topic = "node";
        b.name = n.name;
        b.title = n.lines.empty() ? "(says nothing)" : n.lines.front();
        b.lane = "tree";
        b.ends = n.ends;
        b.live = n.reached;
        g.nodes.push_back(b);
    }
    for (const auto& a : arrows) {
        if (!Find(a.to)) continue;
        StoryGraph::Edge e{a.kind == Arrow::Kind::START ? std::string(START) : BlockId(a.from), BlockId(a.to)};
        if (e.from != e.to && std::find(g.edges.begin(), g.edges.end(), e) == g.edges.end()) g.edges.push_back(e);
    }
    return g;
}

std::string DialogueGraph::NodeOf(const std::string& block) { return block.rfind("node:", 0) == 0 ? block.substr(5) : ""; }

// ---- Edits ----

namespace DialogueEditor {

StoryEditor::Edit AsEdit(const std::string& path, const std::string& before, const Result& result) {
    StoryEditor::Edit e;
    e.what = result.what + (result.warning.empty() ? "" : " (" + result.warning + ")");
    if (!result.Ok()) e.error = result.error;
    else e.files.push_back({path, before, result.text});
    return e;
}

std::string FreeName(const std::string& text, const std::string& tree, const std::string& base) {
    const DialogueGraph g = DialogueGraph::Of(text, tree);
    std::string stem;
    for (unsigned char c : base) stem += std::isalnum(c) && c < 128 ? static_cast<char>(std::tolower(c)) : '_';
    if (stem.empty() || !StoryEditor::IsName(stem)) stem = "node";
    std::string name = stem;
    for (int n = 2; g.Find(name); ++n) name = stem + std::to_string(n);
    return name;
}

Result RenameNode(const std::string& text, const std::string& tree, const std::string& from, const std::string& to) {
    const Located l = Locate(text, tree);
    if (!l.error.empty()) return Refused(l.error);
    if (!HasNode(l, from)) return Refused("dialogue " + Quoted(tree) + " has no node " + Quoted(from));
    if (to == from) return Refused("that is its name already");
    if (!StoryEditor::IsName(to)) return Refused("a node's name is letters, digits and _");
    if (HasNode(l, to)) return Refused("dialogue " + Quoted(tree) + " has a node " + Quoted(to) + " already");
    if (const std::string broken = BrokenNaming(l, tree, from); !broken.empty()) return Refused(broken);
    // Every place that names it, as a pointer to the string.
    std::vector<std::string> places;
    if (l.tree.contains("start")) {
        const ordered_json& s = l.tree["start"];
        if (s.is_string() && s.get<std::string>() == from) places.push_back(l.at + "/start");
        for (size_t i = 0; s.is_array() && i < s.size(); ++i)
            if (Str(s[i], "node") == from) places.push_back(l.at + "/start/" + std::to_string(i) + "/node");
    }
    for (const auto& [name, n] : l.tree["nodes"].items()) {
        const std::string at = NodeAt(l, name);
        if (Str(n, "goto") == from) places.push_back(at + "/goto");
        if (n.is_object() && n.contains("choices") && n["choices"].is_array())
            for (size_t i = 0; i < n["choices"].size(); ++i)
                if (Str(n["choices"][i], "goto") == from) places.push_back(at + "/choices/" + std::to_string(i) + "/goto");
        if (n.is_object() && n.contains("present") && n["present"].is_object())
            for (const auto& [thing, target] : n["present"].items())
                if (target.is_string() && target.get<std::string>() == from) places.push_back(at + "/present/" + Token(thing));
    }
    std::string out = text, error;
    for (const auto& p : places)
        if (!JsonEdit::ReplaceString(out, p, from, to, out, error)) return Refused("dialogues.json: " + error);
    if (!JsonEdit::RenameMember(out, l.at + "/nodes", from, to, out, error)) return Refused("dialogues.json: " + error);
    return Done(text, out, tree,
                "renamed the node " + Quoted(from) + " of " + Quoted(tree) + " to " + Quoted(to) + " (and " +
                    std::to_string(places.size()) + (places.size() == 1 ? " arrow to it)" : " arrows to it)"));
}

Result NewChoice(const std::string& text, const std::string& name, const std::vector<std::string>& lines, std::string* id) {
    const ordered_json file = ordered_json::parse(text, nullptr, false);
    if (!file.is_object() || !file.contains("dialogues") || !file["dialogues"].is_array())
        return Refused("dialogues.json has no list of dialogues: mend it first");
    std::vector<std::string> asks;
    std::copy_if(lines.begin(), lines.end(), std::back_inserter(asks), [](const std::string& s) { return !s.empty(); });
    if (asks.empty()) return Refused("they say nothing yet, so there is no question");
    const auto trees = DialogueGraph::Trees(text);
    const std::string made = StoryEditor::IdFrom(name, {trees.begin(), trees.end()}, "talk");
    const auto says = [](const char* line) { return ordered_json{{"lines", ordered_json::array({line})}}; };
    const ordered_json answers = ordered_json::array({{{"text", "Yes."}, {"goto", "yes"}}, {{"text", "No."}, {"goto", "no"}}});
    const ordered_json tree = {{"id", made},
                               {"start", "ask"},
                               {"nodes", {{"ask", {{"lines", asks}, {"choices", answers}}}, {"yes", says("Good.")}, {"no", says("Another time, then.")}}}};
    std::string out, error;
    if (!JsonEdit::InsertItem(text, "/dialogues", file["dialogues"].size(), tree, out, error)) return Refused("dialogues.json: " + error);
    if (id) *id = made;
    return Done(text, out, made, "a first conversation, " + Quoted(made));
}

Result AddNode(const std::string& text, const std::string& tree, const std::string& name, const std::vector<std::string>& lines,
               const std::string& from, const std::string& choice) {
    const Located l = Locate(text, tree);
    if (!l.error.empty()) return Refused(l.error);
    if (!StoryEditor::IsName(name)) return Refused("a node's name is letters, digits and _");
    if (HasNode(l, name)) return Refused("dialogue " + Quoted(tree) + " has a node " + Quoted(name) + " already");
    if (!from.empty() && !HasNode(l, from)) return Refused("dialogue " + Quoted(tree) + " has no node " + Quoted(from));
    ordered_json node = ordered_json::object();
    if (!lines.empty()) node["lines"] = lines;
    std::string out = text, error, what = "new node " + Quoted(name) + " in " + Quoted(tree);
    const ordered_json& source = from.empty() ? ordered_json() : l.tree["nodes"][from];
    if (!from.empty() && choice.empty()) {   // between from and where it went
        if (!Str(source, "goto").empty()) node["goto"] = Str(source, "goto");
        what += ", after " + Quoted(from);
    }
    if (!JsonEdit::SetMember(out, l.at + "/nodes", name, node, out, error)) return Refused("dialogues.json: " + error);
    if (!from.empty() && choice.empty()) {
        if (!JsonEdit::SetMember(out, NodeAt(l, from), "goto", name, out, error)) return Refused("dialogues.json: " + error);
    } else if (!from.empty()) {
        ordered_json choices = source.is_object() && source.contains("choices") && source["choices"].is_array()
                                   ? source["choices"]
                                   : ordered_json::array();
        choices.push_back(ordered_json{{"text", choice}, {"goto", name}});
        if (!JsonEdit::SetMember(out, NodeAt(l, from), "choices", choices, out, error)) return Refused("dialogues.json: " + error);
        what += ", the choice " + Quoted(choice) + " of " + Quoted(from);
    }
    return Done(text, out, tree, what);
}

Result RemoveNode(const std::string& text, const std::string& tree, const std::string& node) {
    const Located l = Locate(text, tree);
    if (!l.error.empty()) return Refused(l.error);
    if (!HasNode(l, node)) return Refused("dialogue " + Quoted(tree) + " has no node " + Quoted(node));
    if (l.tree["nodes"].size() == 1) return Refused("a dialogue needs a node: " + Quoted(node) + " is its last");
    const auto leading = DialogueGraph::Of(text, tree).LeadingTo(node);
    std::vector<std::string> others;
    for (const auto& w : leading)
        if (w.rfind(Quoted(node), 0) != 0) others.push_back(w);   // its own arrows to itself go with it
    if (!others.empty()) {
        std::string list;
        for (size_t i = 0; i < others.size(); ++i) list += (i ? "; " : "") + others[i];
        return Refused(Quoted(node) + " is still led to by " + list + ": change that first");
    }
    if (const std::string broken = BrokenNaming(l, tree, node, node); !broken.empty()) return Refused(broken);
    std::string out, error;
    if (!JsonEdit::RemoveMember(text, l.at + "/nodes", node, out, error)) return Refused("dialogues.json: " + error);
    return Done(text, out, tree, "took the node " + Quoted(node) + " out of " + Quoted(tree));
}

Result SetLines(const std::string& text, const std::string& tree, const std::string& node, const std::vector<std::string>& lines) {
    const Located l = Locate(text, tree);
    if (!l.error.empty()) return Refused(l.error);
    if (!HasNode(l, node)) return Refused("dialogue " + Quoted(tree) + " has no node " + Quoted(node));
    const ordered_json& n = l.tree["nodes"][node];
    if (std::any_of(lines.begin(), lines.end(), [](const std::string& s) { return s.empty(); }))
        return Refused("a line can't be empty");
    std::string out = text, error;
    const bool has = n.is_object() && n.contains("lines");
    if (has && n["lines"].is_string() && lines.size() == 1 && n["lines"].get<std::string>() == lines[0])
        return Refused("changed what " + Quoted(node) + " says: nothing to change");
    if (!Put(out, NodeAt(l, node), "lines", lines.empty() ? ordered_json() : ordered_json(lines), has, error))
        return Refused("dialogues.json: " + error);
    return Done(text, out, tree, "changed what " + Quoted(node) + " says");
}

Result SetEffects(const std::string& text, const std::string& tree, const std::string& node, const ordered_json& effects) {
    const Located l = Locate(text, tree);
    if (!l.error.empty()) return Refused(l.error);
    if (!HasNode(l, node)) return Refused("dialogue " + Quoted(tree) + " has no node " + Quoted(node));
    std::string out = text, error;
    if (!Put(out, NodeAt(l, node), "then", effects, l.tree["nodes"][node].contains("then"), error))
        return Refused("dialogues.json: " + error);
    return Done(text, out, tree, "changed what " + Quoted(node) + " does");
}

Result Link(const std::string& text, const std::string& tree, const std::string& node, const std::string& to) {
    const Located l = Locate(text, tree);
    if (!l.error.empty()) return Refused(l.error);
    if (!HasNode(l, node)) return Refused("dialogue " + Quoted(tree) + " has no node " + Quoted(node));
    if (const std::string bad = BadTarget(l, to); !bad.empty()) return Refused(bad);
    std::string out = text, error;
    if (!Put(out, NodeAt(l, node), "goto", to, l.tree["nodes"][node].contains("goto"), error))
        return Refused("dialogues.json: " + error);
    return Done(text, out, tree, to.empty() ? "the dialogue ends after " + Quoted(node) : Quoted(node) + " goes on to " + Quoted(to));
}

namespace {

// The node's choices, checked: refused (with `r`) if there is no such node.
bool Choices(const Located& l, const std::string& tree, const std::string& node, ordered_json& choices, Result& r) {
    if (!l.error.empty()) {
        r = Refused(l.error);
        return false;
    }
    if (!HasNode(l, node)) {
        r = Refused("dialogue " + Quoted(tree) + " has no node " + Quoted(node));
        return false;
    }
    const ordered_json& n = l.tree["nodes"][node];
    choices = n.is_object() && n.contains("choices") && n["choices"].is_array() ? n["choices"] : ordered_json::array();
    return true;
}

// The node's whole choices list written anew (none: the field goes).
Result WriteChoices(const std::string& text, const Located& l, const std::string& tree, const std::string& node,
                    const ordered_json& choices, const std::string& what) {
    std::string out = text, error;
    if (!Put(out, NodeAt(l, node), "choices", choices, l.tree["nodes"][node].contains("choices"), error))
        return Refused("dialogues.json: " + error);
    return Done(text, out, tree, what);
}

}  // namespace

Result AddChoice(const std::string& text, const std::string& tree, const std::string& node, const std::string& choice,
                 const std::string& to) {
    const Located l = Locate(text, tree);
    ordered_json choices;
    Result r;
    if (!Choices(l, tree, node, choices, r)) return r;
    if (choice.empty()) return Refused("a choice needs words to say");
    if (const std::string bad = BadTarget(l, to); !bad.empty()) return Refused(bad);
    ordered_json c = {{"text", choice}};
    if (!to.empty()) c["goto"] = to;
    choices.push_back(c);
    return WriteChoices(text, l, tree, node, choices, "new choice " + Quoted(choice) + " for " + Quoted(node));
}

Result SetChoice(const std::string& text, const std::string& tree, const std::string& node, size_t index,
                 const std::string& field, const ordered_json& value) {
    const Located l = Locate(text, tree);
    ordered_json choices;
    Result r;
    if (!Choices(l, tree, node, choices, r)) return r;
    if (index >= choices.size()) return Refused(Quoted(node) + " has no choice " + std::to_string(index + 1));
    if (field != "text" && field != "goto" && field != "if" && field != "then")
        return Refused("a choice has no \"" + field + "\" to change here");
    if (field == "text" && (!value.is_string() || value.get<std::string>().empty())) return Refused("a choice needs words to say");
    if (field == "goto") {
        if (!value.is_null() && !value.is_string()) return Refused("a choice goes to a node");
        if (const std::string bad = BadTarget(l, value.is_string() ? value.get<std::string>() : ""); !bad.empty()) return Refused(bad);
    }
    const std::string at = NodeAt(l, node) + "/choices/" + std::to_string(index);
    std::string out = text, error;
    if (!Put(out, at, field, value, choices[index].contains(field), error)) return Refused("dialogues.json: " + error);
    const std::string said = Quoted(Str(choices[index], "text"));
    const std::string what = field == "text"   ? "changed the words of the choice " + said
                             : field == "goto" ? (Empty(value) ? "the choice " + said + " ends the dialogue"
                                                               : "the choice " + said + " goes to " + Quoted(value.get<std::string>()))
                             : field == "if"   ? "changed when the choice " + said + " is offered"
                                               : "changed what the choice " + said + " does";
    return Done(text, out, tree, what);
}

Result RemoveChoice(const std::string& text, const std::string& tree, const std::string& node, size_t index) {
    const Located l = Locate(text, tree);
    ordered_json choices;
    Result r;
    if (!Choices(l, tree, node, choices, r)) return r;
    if (index >= choices.size()) return Refused(Quoted(node) + " has no choice " + std::to_string(index + 1));
    const std::string said = Str(choices[index], "text");
    choices.erase(choices.begin() + static_cast<std::ptrdiff_t>(index));
    return WriteChoices(text, l, tree, node, choices, "took the choice " + Quoted(said) + " away from " + Quoted(node));
}

Result MoveChoice(const std::string& text, const std::string& tree, const std::string& node, size_t index, int by) {
    const Located l = Locate(text, tree);
    ordered_json choices;
    Result r;
    if (!Choices(l, tree, node, choices, r)) return r;
    const long to = static_cast<long>(index) + by;
    if (index >= choices.size() || to < 0 || to >= static_cast<long>(choices.size()))
        return Refused("the choice can't go further " + std::string(by < 0 ? "up" : "down"));
    const std::string said = Str(choices[index], "text");
    std::swap(choices[index], choices[static_cast<size_t>(to)]);
    return WriteChoices(text, l, tree, node, choices, "moved the choice " + Quoted(said) + (by < 0 ? " up" : " down"));
}

Result SetPresent(const std::string& text, const std::string& tree, const std::string& node, const std::string& thing,
                  const std::string& to, const std::vector<std::string>* things) {
    const Located l = Locate(text, tree);
    if (!l.error.empty()) return Refused(l.error);
    if (!HasNode(l, node)) return Refused("dialogue " + Quoted(tree) + " has no node " + Quoted(node));
    if (thing.empty()) return Refused("show what?");
    if (thing != "default" && things && std::find(things->begin(), things->end(), thing) == things->end())
        return Refused("there is no " + Quoted(thing) + " to show");
    if (const std::string bad = BadTarget(l, to); !bad.empty()) return Refused(bad);
    const ordered_json& n = l.tree["nodes"][node];
    const bool has = n.is_object() && n.contains("present") && n["present"].is_object();
    const std::string at = NodeAt(l, node);
    std::string out = text, error;
    if (to.empty()) {
        if (!has || !n["present"].contains(thing)) return Refused(Quoted(node) + " takes no " + Quoted(thing));
        if (thing == "default" && n["present"].size() > 1)
            return Refused("showing anything else must lead somewhere while other things are listed: take them away first");
        if (n["present"].size() == 1) {
            if (!JsonEdit::RemoveMember(out, at, "present", out, error)) return Refused("dialogues.json: " + error);
            return Done(text, out, tree, Quoted(node) + " no longer takes things shown");
        }
        if (!JsonEdit::RemoveMember(out, at + "/present", thing, out, error)) return Refused("dialogues.json: " + error);
        return Done(text, out, tree, "showing " + thing + " in " + Quoted(node) + " leads where anything else does");
    }
    if (!has) {
        if (thing != "default") return Refused("first say where showing anything leads (\"default\")");
        if (!JsonEdit::SetMember(out, at, "present", ordered_json{{"default", to}}, out, error))
            return Refused("dialogues.json: " + error);
        return Done(text, out, tree, Quoted(node) + " takes things shown, and goes to " + Quoted(to));
    }
    if (!JsonEdit::SetMember(out, at + "/present", thing, to, out, error)) return Refused("dialogues.json: " + error);
    return Done(text, out, tree,
                (thing == "default" ? std::string("showing anything else") : "showing " + thing) + " in " + Quoted(node) +
                    " goes to " + Quoted(to));
}

Result SetStart(const std::string& text, const std::string& tree, size_t index, const std::string& node) {
    const Located l = Locate(text, tree);
    if (!l.error.empty()) return Refused(l.error);
    if (node.empty() || !HasNode(l, node)) return Refused("dialogue " + Quoted(tree) + " has no node " + Quoted(node) + " to start at");
    const ordered_json start = StartList(l.tree);
    if (index >= start.size()) return Refused("the start has no entry " + std::to_string(index + 1));
    std::string out = text, error;
    const bool ok = l.tree["start"].is_string() ? JsonEdit::SetMember(out, l.at, "start", node, out, error)
                                                : JsonEdit::SetMember(out, l.at + "/start/" + std::to_string(index), "node", node, out, error);
    if (!ok) return Refused("dialogues.json: " + error);
    return Done(text, out, tree, Quoted(tree) + " starts at " + Quoted(node));
}

Result SetStartIf(const std::string& text, const std::string& tree, size_t index, const ordered_json& conditions) {
    const Located l = Locate(text, tree);
    if (!l.error.empty()) return Refused(l.error);
    const ordered_json start = StartList(l.tree);
    if (index >= start.size()) return Refused("the start has no entry " + std::to_string(index + 1));
    std::string out = text, error;
    const std::string what = "changed when " + Quoted(tree) + " starts at " + Quoted(Str(start[index], "node"));
    if (l.tree["start"].is_string()) {
        if (Empty(conditions)) return Refused(what + ": nothing to change");
        if (!JsonEdit::SetMember(out, l.at, "start",
                                 ordered_json::array({ordered_json{{"if", conditions}, {"node", Str(start[index], "node")}}}), out, error))
            return Refused("dialogues.json: " + error);
        return Done(text, out, tree, what);
    }
    if (!Put(out, l.at + "/start/" + std::to_string(index), "if", conditions, start[index].contains("if"), error))
        return Refused("dialogues.json: " + error);
    return Done(text, out, tree, what);
}

Result AddStart(const std::string& text, const std::string& tree, const std::string& node) {
    const Located l = Locate(text, tree);
    if (!l.error.empty()) return Refused(l.error);
    if (node.empty() || !HasNode(l, node)) return Refused("dialogue " + Quoted(tree) + " has no node " + Quoted(node) + " to start at");
    ordered_json start = StartList(l.tree);
    const ordered_json entry = {{"if", ordered_json::array()}, {"node", node}};
    start.insert(start.empty() ? start.end() : start.end() - 1, entry);
    std::string out = text, error;
    if (!JsonEdit::SetMember(out, l.at, "start", start, out, error)) return Refused("dialogues.json: " + error);
    return Done(text, out, tree, Quoted(tree) + " can start at " + Quoted(node) + " (give it conditions)");
}

Result RemoveStart(const std::string& text, const std::string& tree, size_t index) {
    const Located l = Locate(text, tree);
    if (!l.error.empty()) return Refused(l.error);
    ordered_json start = StartList(l.tree);
    if (index >= start.size()) return Refused("the start has no entry " + std::to_string(index + 1));
    if (start.size() == 1) return Refused("a dialogue needs somewhere to start");
    const std::string node = Str(start[index], "node");
    start.erase(start.begin() + static_cast<std::ptrdiff_t>(index));
    std::string out = text, error;
    if (!JsonEdit::SetMember(out, l.at, "start", start, out, error)) return Refused("dialogues.json: " + error);
    return Done(text, out, tree, Quoted(tree) + " no longer starts at " + Quoted(node) + " there");
}

}  // namespace DialogueEditor
