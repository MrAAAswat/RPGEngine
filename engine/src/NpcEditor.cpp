#include "NpcEditor.hpp"

#include "Fields.hpp"
#include "RuleForm.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <set>

namespace fs = std::filesystem;
using nlohmann::json;
using nlohmann::ordered_json;

namespace NpcEditor {

namespace {

// Every field the game reads from an NPC (Map::LoadNPCsFromJSON, NpcRules, MapCatalog), and "name".
const std::set<std::string> KNOWN = {"$comment",   "id",       "name",          "texture",   "facing",     "movement",
                                     "visible",    "visibleIf", "looks",        "dialogue",  "then",       "flagOnInteract",
                                     "sightRange", "sightDirection", "visualOffsetY", "zIndex", "dynamicZ"};
const char* const DIRECTIONS[] = {"Down", "Up", "Left", "Right"};

std::string Lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

std::string Short(std::string s) {
    if (s.size() > 60) s = s.substr(0, 57) + "...";
    return s;
}

}  // namespace

int FreeId(const MapCatalog& catalog) {
    for (const auto& [first, last] : {std::pair{FIRST_ID, LAST_ID}, std::pair{MORE_FIRST, MORE_LAST}})
        for (int id = first; id <= last; ++id)
            if (!catalog.Find(id, false)) return id;
    return 0;
}

std::vector<std::string> Sprites(const std::vector<std::string>& resourceRoots) {
    std::set<std::string> names;
    const std::string ending = "_Down.png";
    for (const auto& root : resourceRoots) {
        std::error_code ec;
        for (const auto& file : fs::directory_iterator(fs::u8path(root) / "npcs", ec)) {
            const std::string name = file.path().filename().u8string();
            if (name.size() > ending.size() && name.compare(name.size() - ending.size(), ending.size(), ending) == 0)
                names.insert(name.substr(0, name.size() - ending.size()));
        }
    }
    return {names.begin(), names.end()};
}

std::string Problem(const PersonForm& form, const MapCatalog& catalog, const std::vector<std::string>& sprites) {
    if (form.name.find_first_not_of(' ') == std::string::npos) return "give the person a name";
    if (form.texture.empty()) return "choose how they look";
    if (std::find(sprites.begin(), sprites.end(), form.texture) == sprites.end())
        return "there is no picture npcs/" + form.texture + "_Down.png";
    if (std::find(std::begin(DIRECTIONS), std::end(DIRECTIONS), form.facing) == std::end(DIRECTIONS))
        return "they face Down, Up, Left or Right";
    for (const auto& e : catalog.Entries())
        if (e.kind == EntryKind::NPC && Lower(e.label) == Lower(form.name))
            return "NPC " + std::to_string(e.id) + " already has that name";
    if (FreeId(catalog) == 0) return "every NPC id is used";
    return "";
}

ordered_json NewEntry(const PersonForm& form) {
    ordered_json e = ordered_json::object();
    e["name"] = form.name;
    e["texture"] = form.texture;
    e["facing"] = form.facing;
    e["movement"] = form.wanders ? ordered_json{{"type", "WANDER"}, {"wanderRadius", 2}, {"moveInterval", 2.0}}
                                 : ordered_json{{"type", "STILL"}};
    if (!form.lines.empty()) e["dialogue"] = ordered_json::array({ordered_json{{"lines", form.lines}}});
    return e;
}

ordered_json LikeThis(const ordered_json& entry, const std::string& name) {
    ordered_json e = ordered_json::object();
    if (!name.empty()) e["name"] = name;
    for (const auto& [key, value] : entry.items())
        if (key != "id" && key != "name") e[key] = value;
    return e;
}

ordered_json WithId(const ordered_json& entry, int id) {
    ordered_json e = {{"id", id}};
    for (const auto& [key, value] : entry.items())
        if (key != "id") e[key] = value;
    return e;
}

std::vector<std::string> Warnings(const json& entry, const std::function<bool(const std::string&)>& exists) {
    std::vector<std::string> warnings;
    if (!entry.is_object()) return warnings;
    std::vector<std::string> unknown;
    for (const auto& [key, value] : entry.items())
        if (!KNOWN.count(key)) unknown.push_back(key);
    if (!unknown.empty()) {
        std::string list;
        for (const auto& u : unknown) list += (list.empty() ? "" : ", ") + u;
        warnings.push_back("the game doesn't read: " + list);
    }
    const auto sight = entry.value("sightRange", json(0));
    if (entry.contains("flagOnInteract") && !(sight.is_number() && sight.get<double>() > 0))
        warnings.push_back("flagOnInteract \"" + Fields(entry).Text("flagOnInteract", "") +
                           "\" is never set: only an NPC with sightRange sets it, when it walks up");
    const std::string texture = Fields(entry).Text("texture", ""), type = Fields(entry).Object("movement").Text("type", "STILL");
    if (!texture.empty() && exists("npcs/" + texture + "_Down.png")) {
        std::vector<std::string> wanted;
        if (type == "WANDER" || type == "PATROL") wanted = {"Up", "Left", "Right"};
        else if (const std::string facing = Fields(entry).Text("facing", "Down"); facing != "Down") wanted = {facing};
        std::string missing;
        for (const auto& d : wanted)
            if (!exists("npcs/" + texture + "_" + d + ".png")) missing += (missing.empty() ? "" : ", ") + d;
        if (!missing.empty())
            warnings.push_back(std::string(wanted.size() > 1 ? "missing walk directions: " : "no picture facing ") + missing +
                               " (" + texture + "_<direction>.png); another is shown");
    }
    return warnings;
}

std::vector<std::pair<std::string, std::string>> Summary(const json& entry) {
    std::vector<std::pair<std::string, std::string>> lines;
    if (!entry.is_object()) return lines;
    const Fields f(entry);   // the checks name a value of the wrong type
    lines.emplace_back("name", entry.contains("name") ? f.Text("name", "") : "(none)");
    lines.emplace_back("looks like", f.Text("texture", "?") + ", facing " + f.Text("facing", "Down"));
    const std::string type = f.Object("movement").Text("type", "STILL");
    lines.emplace_back("moves", type == "WANDER" ? "wanders" : type == "PATROL" ? "patrols" : "stands still");
    const std::string looking = f.Text("sightDirection", "");
    if (f.Whole("sightRange", 0) > 0)
        lines.emplace_back("sees", std::to_string(f.Whole("sightRange", 0)) + " cells " + (looking.empty() ? "Down" : looking) +
                                       ", then walks up" + (entry.contains("flagOnInteract") ? " and sets " + f.Text("flagOnInteract", "") : ""));
    if (entry.contains("visibleIf")) lines.emplace_back("appears when", Short(RuleForm::Describe(ordered_json(entry["visibleIf"]), RuleForm::Mode::CONDITIONS)));
    if (!f.Bool("visible", true)) lines.emplace_back("appears", "never (visible: false)");
    if (entry.contains("looks") && entry["looks"].is_array())
        lines.emplace_back("other looks", std::to_string(entry["looks"].size()) + ", each with a condition");
    const json& dialogue = entry.contains("dialogue") ? entry["dialogue"] : json();
    if (dialogue.is_string()) lines.emplace_back("says", "the conversation \"" + dialogue.get<std::string>() + "\" (dialogues.json)");
    else if (dialogue.is_array())
        for (const auto& d : dialogue) {
            if (!d.is_object() || !d.contains("lines") || !d["lines"].is_array() || d["lines"].empty()) continue;
            const std::string first = d["lines"][0].is_string() ? d["lines"][0].get<std::string>() : "";
            lines.emplace_back(d.contains("if") ? "says, if " + Short(RuleForm::Describe(ordered_json(d["if"]), RuleForm::Mode::CONDITIONS)) : "says", Short(first));
        }
    if (entry.contains("then")) lines.emplace_back("after talking", Short(RuleForm::Describe(ordered_json(entry["then"]), RuleForm::Mode::EFFECTS)));
    return lines;
}

std::string ConversationBlocked(const ordered_json& dialogue) {
    if (dialogue.is_array())
        for (const auto& entry : dialogue) {
            if (!entry.is_object() || !entry.contains("lines")) continue;
            for (const auto& line : ArgValue::List(entry["lines"]))
                if (!line.empty()) return "Take the lines away first: a conversation would replace them.";
        }
    return "";
}

namespace {

bool Always(const ordered_json& entry) { return !entry.contains("if") || entry["if"].is_null() || entry["if"].empty(); }

}  // namespace

std::string ChoiceBlocked(const ordered_json& dialogue) {
    bool says = false, moments = dialogue.is_array() && dialogue.size() > 1;
    if (dialogue.is_array())
        for (const auto& entry : dialogue) {
            if (!entry.is_object() || !entry.contains("lines")) continue;
            const auto lines = ArgValue::List(entry["lines"]);
            says = says || std::any_of(lines.begin(), lines.end(), [](const std::string& l) { return !l.empty(); });
            moments = moments || !Always(entry);
        }
    if (!says) return "Write what they say first: it becomes the question.";
    return moments ? "They say other things at other moments, which would be lost. It works for somebody who always says the same." : "";
}

bool NeverSaid(const ordered_json& dialogue, size_t index) {
    if (!dialogue.is_array()) return false;
    for (size_t i = 0; i < index && i < dialogue.size(); ++i) {
        const ordered_json& e = dialogue[i];
        if (e.is_object() && e.contains("lines") && e["lines"].is_array() && Always(e)) return true;
    }
    return false;
}

const std::vector<std::string>& MovementTypes() {
    static const std::vector<std::string> types = {"STILL", "WANDER", "PATROL", "LOOK_AROUND"};
    return types;
}

Movement MovementOf(const nlohmann::ordered_json& movement) {
    Movement m;
    if (!movement.is_object()) return m;
    if (movement.contains("type") && movement["type"].is_string()) m.type = movement["type"].get<std::string>();
    if (movement.contains("wanderRadius") && movement["wanderRadius"].is_number()) m.radius = movement["wanderRadius"].get<int>();
    if (movement.contains("moveInterval") && movement["moveInterval"].is_number()) m.interval = movement["moveInterval"].get<float>();
    if (movement.contains("patrolPoints") && movement["patrolPoints"].is_array())
        for (const auto& p : movement["patrolPoints"])
            if (p.is_object() && p.contains("x") && p.contains("y") && p["x"].is_number_integer() && p["y"].is_number_integer())
                m.points.emplace_back(p["x"].get<int>(), p["y"].get<int>());
    return m;
}

nlohmann::ordered_json FromMovement(const Movement& m, const nlohmann::ordered_json& movement) {
    const Movement was = MovementOf(movement);
    nlohmann::ordered_json out = movement.is_object() ? movement : nlohmann::ordered_json::object();
    if (m.type != was.type || !out.contains("type")) out["type"] = m.type;
    if (m.radius != was.radius) out["wanderRadius"] = m.radius;
    if (m.interval != was.interval) out["moveInterval"] = std::round(m.interval * 100.0f) / 100.0f;
    if (m.points != was.points) {
        nlohmann::ordered_json points = nlohmann::ordered_json::array();
        for (const auto& [x, y] : m.points) points.push_back({{"x", x}, {"y", y}});
        out["patrolPoints"] = points;
    }
    return out;
}

}  // namespace NpcEditor
