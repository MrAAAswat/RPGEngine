#include "EndingEditor.hpp"

#include "JsonEdit.hpp"

#include <algorithm>
#include <filesystem>
#include <optional>
#include <set>

namespace fs = std::filesystem;
using json = nlohmann::json;
using ordered_json = nlohmann::ordered_json;

namespace EndingEditor {

namespace {

using StoryEditor::Detail::One;
using StoryEditor::Detail::Read;
using StoryEditor::Detail::Refused;

std::string Quoted(const std::string& s) { return "\"" + s + "\""; }

// A data file's text, and where an entry of it is.
struct Target {
    std::string file;      // "story.json"
    std::string path, text;
    ordered_json entry;    // as written
    std::string at;        // its pointer: "/endings/0"
    std::string error;
};

Target Find(const std::string& root, const StoryRef& entry) {
    Target t;
    const auto place = StoryRef{entry.kind, entry.id, ""}.Resolve(root);
    if (!place) {
        t.error = entry.kind == "ending" ? "story.json has no ending " + Quoted(entry.id) : "there is no " + entry.kind + " " + Quoted(entry.id);
        return t;
    }
    t.file = place->file.substr(place->file.find('/') + 1);
    t.path = root + "/" + place->file;
    t.at = place->pointer;
    const ordered_json file = Read(t.path, t.text) ? ordered_json::parse(t.text, nullptr, false) : ordered_json();
    if (!file.contains(ordered_json::json_pointer(t.at))) t.error = "can't read " + t.file;
    else t.entry = file[ordered_json::json_pointer(t.at)];
    return t;
}
Target FindEnding(const std::string& root, const std::string& id) { return Find(root, {"ending", id, ""}); }

// A change made by JsonEdit to the file of `t`, as an Edit.
Edit Made(const Target& t, const std::string& what, bool done, const std::string& after, const std::string& error) {
    return done ? One(what, t.path, t.text, after) : Refused(t.file + ": " + error);
}

ordered_json AsList(const ordered_json& steps) {
    return steps.is_array() ? steps : steps.is_null() ? ordered_json::array() : ordered_json::array({steps});
}

// A step that asks for an ending and does nothing else: {"ending": ID}, alone or in an "if".
struct Step {
    std::string ending;
    ordered_json onlyIf;   // null: none
};
std::optional<Step> StepOf(const ordered_json& step) {
    if (!step.is_object()) return std::nullopt;
    if (step.size() == 1 && step.contains("ending") && step["ending"].is_string()) return Step{step["ending"].get<std::string>(), nullptr};
    if (step.size() != 2 || !step.contains("if") || !step.contains("then")) return std::nullopt;
    const ordered_json inside = AsList(step["then"]);
    if (inside.size() != 1 || inside[0].contains("if")) return std::nullopt;
    auto found = StepOf(inside[0]);
    if (found) found->onlyIf = step["if"];
    return found;
}
ordered_json StepFor(const std::string& id, const ordered_json& onlyIf) {
    const ordered_json step = {{"ending", id}};
    return onlyIf.is_null() ? step : ordered_json{{"if", onlyIf}, {"then", ordered_json::array({step})}};
}

// The parts of a JSON pointer: "/nodes/ask" -> nodes, ask.
std::vector<std::string> Parts(const std::string& pointer) {
    std::vector<std::string> parts;
    for (size_t from = 1; from <= pointer.size() && !pointer.empty();) {
        const size_t to = std::min(pointer.find('/', from), pointer.size());
        std::string part = pointer.substr(from, to - from);
        for (size_t k = 0; (k = part.find('~', k)) != std::string::npos; ++k) part.replace(k, 2, part.compare(k, 2, "~1") == 0 ? "/" : "~");
        parts.push_back(part);
        from = to + 1;
    }
    return parts;
}

bool IsNumber(const std::string& s) { return !s.empty() && std::all_of(s.begin(), s.end(), [](unsigned char c) { return c >= '0' && c <= '9'; }); }

// The list of steps (the "then" of a person, an answer, a node or a trigger) a use stands
// in, and which step of it: of npc:104#/then/2/if/..., the person and 2.
struct Spot {
    std::string owner;   // the pointer, inside the entry, of what has the "then"
    size_t step = 0;
    std::vector<std::string> parts;   // of the owner
};
std::optional<Spot> SpotOf(const StoryRef& where) {
    const auto parts = Parts(where.pointer);
    size_t owner = 0;   // how many parts lead to what has the "then"
    if (where.kind == "dialogue") owner = parts.size() > 2 && parts[2] == "choices" ? 4 : 2;
    else if (where.kind != "npc" && where.kind != "trigger") return std::nullopt;
    if (parts.size() <= owner + 1 || parts[owner] != "then") return std::nullopt;
    Spot spot;
    spot.parts.assign(parts.begin(), parts.begin() + static_cast<std::ptrdiff_t>(owner));
    StoryRef ref;
    for (const auto& p : spot.parts) ref = ref.Child(p);
    spot.owner = ref.pointer;
    const std::string& next = parts[owner + 1];   // the step's place; one step written without a list has none
    if (IsNumber(next)) spot.step = std::stoul(next);
    return spot;
}

// The steps of `owner` in an entry, as a list.
ordered_json StepsIn(const ordered_json& entry, const std::string& owner) {
    const ordered_json::json_pointer at(owner);
    if (!entry.contains(at) || !entry[at].is_object() || !entry[at].contains("then")) return ordered_json::array();
    return AsList(entry[at]["then"]);
}

// The ending that always ends the game before the step at `where` of an entry is come to, or "":
// it stands before it, under no "if", in the same list of steps or in one around it.
std::string EndedBefore(const ordered_json& entry, const std::string& where, const std::string& id, const std::set<std::string>& over) {
    if (!over.count(id)) return "";   // one the player goes on after is shown first, wherever it stands
    const auto parts = Parts(where);
    StoryRef at;
    for (size_t i = 0; i + 1 < parts.size(); ++i) {
        at = at.Child(parts[i]);
        const ordered_json::json_pointer list(at.pointer);
        if ((parts[i] != "then" && parts[i] != "else") || !IsNumber(parts[i + 1]) || !entry.contains(list) || !entry[list].is_array()) continue;
        for (size_t k = 0; k < std::min<size_t>(std::stoul(parts[i + 1]), entry[list].size()); ++k)
            if (const auto step = StepOf(entry[list][k]); step && step->onlyIf.is_null() && step->ending != id && over.count(step->ending)) return step->ending;
    }
    return "";
}

// The endings of story.json after which the game is over.
std::set<std::string> GameOvers(const std::string& root) {
    std::set<std::string> out;
    std::string text;
    const json story = Read(root + "/data/story.json", text) ? json::parse(text, nullptr, false) : json();
    if (story.is_object() && story.contains("endings") && story["endings"].is_array())
        for (const auto& e : story["endings"])
            if (e.is_object() && e.contains("id") && e["id"].is_string() && !(e.contains("goOn") && e["goOn"] == true)) out.insert(e["id"].get<std::string>());
    return out;
}

// Puts `step` first among the steps of `owner`, after the endings that come before it.
bool AddStep(const Target& t, const std::string& owner, const ordered_json& step, std::string& out, std::string& error) {
    const std::string at = t.at + owner;
    const ordered_json steps = StepsIn(t.entry, owner);
    const bool always = StepOf(step)->onlyIf.is_null();
    size_t index = 0;
    for (; index < steps.size(); ++index) {
        const auto other = StepOf(steps[index]);
        if (!other || (!always && other->onlyIf.is_null())) break;
    }
    const ordered_json& object = t.entry[ordered_json::json_pointer(owner)];
    if (object.contains("then") && object["then"].is_array()) return JsonEdit::InsertItem(t.text, at + "/then", index, step, out, error);
    ordered_json list = steps;   // none yet, or one without a list around it
    list.insert(list.begin() + static_cast<std::ptrdiff_t>(index), step);
    return JsonEdit::SetMember(t.text, at, "then", list, out, error);
}

// The event of a trigger for each kind of place, and the field that says which.
struct Event {
    When when;
    const char *on, *field, *what;
};
constexpr Event EVENTS[] = {{When::ZONE, "ZoneEntered", "zone", "the player walks into the zone "},
                            {When::MAP, "MapEntered", "map", "the player comes to the map "},
                            {When::ITEM, "ItemObtained", "item", "the player gets the item "},
                            {When::MOMENT, "SituationReached", "situation", "the story reaches "}};

// Whether `file` has an entry in `list` whose `key` is `name`.
bool Has(const std::string& root, const char* file, const char* list, const char* key, const std::string& name) {
    std::string text;
    if (!Read(root + "/data/" + file, text) || text.empty()) return false;
    const json j = json::parse(text, nullptr, false);
    if (!j.is_object() || !j.contains(list) || !j[list].is_array()) return false;
    return std::any_of(j[list].begin(), j[list].end(), [&](const json& e) { return e.is_object() && e.contains(key) && e[key] == name; });
}

Edit AddTrigger(const std::string& root, const std::string& id, const Place& place) {
    const Event& event = *std::find_if(std::begin(EVENTS), std::end(EVENTS), [&](const Event& e) { return e.when == place.when; });
    std::error_code ec;
    const bool there = place.when == When::ZONE   ? Has(root, "zones.json", "zones", "id", place.name)
                       : place.when == When::MAP  ? fs::exists(fs::u8path(root + "/maps/" + place.name + "_ground.csv"), ec)
                       : place.when == When::ITEM ? Has(root, "items.json", "items", "name", place.name)
                                                  : Has(root, "story.json", "situations", "id", place.name);
    if (place.name.empty() || !there) return Refused("there is no " + std::string(event.field) + " " + Quoted(place.name));
    const std::string path = root + "/data/triggers.json";
    std::string before;
    if (!Read(path, before)) return Refused("can't read triggers.json");
    std::string text = before.empty() ? StoryEditor::Detail::NewFile(root, "triggers.schema.json", {"triggers"}) : before, error;
    const ordered_json file = ordered_json::parse(text, nullptr, false);
    if (!file.is_object()) return Refused("triggers.json isn't valid JSON: fix it first");
    std::set<std::string> taken;
    ordered_json entry = {{"id", ""}, {"on", event.on}, {event.field, place.name}};
    if (!place.onlyIf.is_null()) entry["if"] = place.onlyIf;
    entry["then"] = ordered_json::array({StepFor(id, nullptr)});
    if (file.contains("triggers") && file["triggers"].is_array())
        for (const auto& t : file["triggers"]) {
            if (!t.is_object() || !t.contains("id") || !t["id"].is_string()) continue;
            taken.insert(t["id"].get<std::string>());
            json same = json::parse(entry.dump()), other = json::parse(t.dump());
            same.erase("id");
            other.erase("id");
            if (same == other) return Refused("that leads to " + Quoted(id) + " already");
        }
    entry["id"] = StoryEditor::IdFrom(id + "_" + place.name, taken, "ending");
    if (!file.contains("triggers") && !JsonEdit::SetMember(text, "", "triggers", ordered_json::array(), text, error)) return Refused("triggers.json: " + error);
    if (!JsonEdit::Apply(text, {JsonEdit::Change::Insert("triggers", entry)}, text, error)) return Refused("triggers.json: " + error);
    return One("the ending " + Quoted(id) + " comes when " + event.what + Quoted(place.name), path, before, text);
}

std::string PageAt(const Target& t, size_t page) { return t.at + "/pages/" + std::to_string(page); }
bool HasPage(const Target& t, size_t page) {
    return t.entry.contains("pages") && t.entry["pages"].is_array() && page < t.entry["pages"].size() && t.entry["pages"][page].is_object();
}
std::string PageName(const std::string& id, size_t page) { return "page " + std::to_string(page + 1) + " of the ending " + Quoted(id); }
Edit NoPage(const std::string& id, size_t page) { return Refused("the ending " + Quoted(id) + " has no page " + std::to_string(page + 1)); }

}  // namespace

Edit New(const std::string& root, const std::string& title, std::string* id) {
    if (title.empty()) return Refused("a new ending needs a title");
    const std::string path = root + "/data/story.json";
    std::string before, error;
    if (!Read(path, before)) return Refused("can't read story.json");
    std::string text = before.empty() ? StoryEditor::Detail::NewFile(root, "story.schema.json", {"situations", "endings"}) : before;
    const json story = json::parse(text, nullptr, false);
    if (!story.is_object()) return Refused("story.json isn't valid JSON: fix it first");
    std::set<std::string> taken;
    if (story.contains("endings") && story["endings"].is_array())
        for (const auto& e : story["endings"])
            if (e.is_object() && e.contains("id") && e["id"].is_string()) taken.insert(e["id"].get<std::string>());
    const std::string made = StoryEditor::IdFrom(title, taken, "ending");
    const ordered_json page = {{"lines", ordered_json::array()}};
    const ordered_json entry = {{"id", made}, {"title", title}, {"pages", ordered_json::array({page})}};
    for (const char* list : {"situations", "endings"})   // the game wants the first, if it is empty
        if (!story.contains(list) && !JsonEdit::SetMember(text, "", list, ordered_json::array(), text, error)) return Refused("story.json: " + error);
    if (!JsonEdit::Apply(text, {JsonEdit::Change::Insert("endings", entry)}, text, error)) return Refused("story.json: " + error);
    if (id) *id = made;
    return One("new ending " + Quoted(title) + " (" + made + ")", path, before, text);
}

Edit SetTitle(const std::string& root, const std::string& id, const std::string& title) {
    const Target t = FindEnding(root, id);
    if (!t.error.empty()) return Refused(t.error);
    if (title.empty()) return Refused("an ending needs a title");
    std::string out, error;
    const bool done = JsonEdit::SetMember(t.text, t.at, "title", title, out, error);
    return Made(t, "changed the title of the ending " + Quoted(id), done, out, error);
}

Edit SetGoOn(const std::string& root, const std::string& id, bool goOn) {
    const Target t = FindEnding(root, id);
    if (!t.error.empty()) return Refused(t.error);
    const bool now = t.entry.contains("goOn") && t.entry["goOn"] == true;
    std::string out = t.text, error;
    bool done = true;
    for (const char* field : {"goOn", "once"}) {
        if (goOn && now) break;   // it does already, and "once" is as they left it
        if (goOn) done = done && JsonEdit::SetMember(out, t.at, field, true, out, error);
        else if (t.entry.contains(field)) done = done && JsonEdit::RemoveMember(out, t.at, field, out, error);
    }
    return Made(t, goOn ? "the player goes on after the ending " + Quoted(id) : "the game is over after the ending " + Quoted(id), done, out, error);
}

Edit SetOnce(const std::string& root, const std::string& id, bool once) {
    const Target t = FindEnding(root, id);
    if (!t.error.empty()) return Refused(t.error);
    if (!t.entry.contains("goOn") || t.entry["goOn"] != true) return Refused("the game is over after " + Quoted(id) + ": the next one starts from nothing");
    std::string out = t.text, error;
    const bool done = once                           ? JsonEdit::SetMember(t.text, t.at, "once", true, out, error)
                      : !t.entry.contains("once") || JsonEdit::RemoveMember(t.text, t.at, "once", out, error);
    return Made(t, "the ending " + Quoted(id) + (once ? " is shown the first time only" : " is shown every time"), done, out, error);
}

Edit Remove(const std::string& root, const StoryIndex& index, const std::string& id) {
    const Target t = FindEnding(root, id);
    if (!t.error.empty()) return Refused(t.error);
    std::string uses;
    for (const auto& use : index.Of("ending", id)) uses += (uses.empty() ? "" : ", ") + use.label;
    if (!uses.empty()) return Refused("this leads to " + Quoted(id) + " still: " + uses + ". Take that away first");
    if (const std::string broken = StoryEditor::Detail::BrokenNaming(index, "ending", id); !broken.empty()) return Refused(broken);
    std::string out, error;
    const bool done = JsonEdit::Apply(t.text, {JsonEdit::Change::Remove("endings", id)}, out, error);
    return Made(t, "took away the ending " + Quoted(id), done, out, error);
}

Edit AddPage(const std::string& root, const std::string& id) {
    const Target t = FindEnding(root, id);
    if (!t.error.empty()) return Refused(t.error);
    const ordered_json page = {{"lines", ordered_json::array()}};
    const bool list = t.entry.contains("pages") && t.entry["pages"].is_array();
    std::string out, error;
    const bool done = list ? JsonEdit::InsertItem(t.text, t.at + "/pages", t.entry["pages"].size(), page, out, error)
                           : JsonEdit::SetMember(t.text, t.at, "pages", ordered_json::array({page}), out, error);
    return Made(t, "new " + PageName(id, list ? t.entry["pages"].size() : 0), done, out, error);
}

Edit SetPage(const std::string& root, const std::string& id, size_t page, const std::string& field, const ordered_json& value) {
    const Target t = FindEnding(root, id);
    if (!t.error.empty()) return Refused(t.error);
    if (!HasPage(t, page)) return NoPage(id, page);
    if (field != "lines" && field != "if" && field != "else") return Refused("a page has no " + Quoted(field) + " to change here");
    const ordered_json& now = t.entry["pages"][page];
    const bool none = value.is_null() || (value.is_array() && value.empty());
    if (field == "else" && !none && !now.contains("if")) return Refused("words for otherwise need an \"only if\" first");
    std::string out = t.text, error;
    bool done = true;
    if (none && field != "lines") {
        for (const char* gone : {"if", "else"})
            if ((field == "if" || field == gone) && now.contains(gone)) done = done && JsonEdit::RemoveMember(out, PageAt(t, page), gone, out, error);
    } else {
        done = JsonEdit::SetMember(t.text, PageAt(t, page), field, none ? ordered_json::array() : value, out, error);
    }
    const std::string what = field == "lines" ? "changed the words of " : field == "if" ? "changed when the words hold of " : "changed the other words of ";
    return Made(t, what + PageName(id, page), done, out, error);
}

Edit RemovePage(const std::string& root, const std::string& id, size_t page) {
    const Target t = FindEnding(root, id);
    if (!t.error.empty()) return Refused(t.error);
    if (!HasPage(t, page)) return NoPage(id, page);
    std::string out, error;
    const bool done = JsonEdit::RemoveItem(t.text, t.at + "/pages", page, out, error);
    return Made(t, "took away " + PageName(id, page), done, out, error);
}

Edit MovePage(const std::string& root, const std::string& id, size_t page, int by) {
    const Target t = FindEnding(root, id);
    if (!t.error.empty()) return Refused(t.error);
    if (!HasPage(t, page)) return NoPage(id, page);
    const size_t to = page + static_cast<size_t>(by);   // before the first wraps round: no such page either
    if (!HasPage(t, to)) return Refused(PageName(id, page) + " is the " + (by < 0 ? "first" : "last"));
    std::string out, error;
    const bool done = JsonEdit::SwapItems(t.text, t.at + "/pages", page, to, out, error);
    return Made(t, "moved " + PageName(id, page), done, out, error);
}

Edit AddPlace(const std::string& root, const std::string& id, const Place& asked) {
    if (const Target ending = FindEnding(root, id); !ending.error.empty()) return Refused(ending.error);
    Place place = asked;
    if (place.onlyIf.is_array() && place.onlyIf.empty()) place.onlyIf = nullptr;
    if (!place.onlyIf.is_null()) place.onlyIf = AsList(place.onlyIf);
    if (place.when != When::TALK && place.when != When::ANSWER) return AddTrigger(root, id, place);

    StoryRef owner{"npc", std::to_string(place.npc), ""};
    std::string what = "when the player talks to ";
    if (place.when == When::ANSWER) {
        if (!place.onlyIf.is_null()) return Refused("an answer has its own \"offered only if\", in the conversation");
        owner = StoryRef{"dialogue", place.dialogue, ""}.Child("nodes").Child(place.node).Child("choices").Child(place.choice);
    }
    const Target t = Find(root, owner);
    if (!t.error.empty()) return Refused(t.error);
    const ordered_json::json_pointer at(owner.pointer);
    if (!t.entry.contains(at) || !t.entry[at].is_object())
        return Refused("the conversation " + Quoted(place.dialogue) + " has no answer " + std::to_string(place.choice + 1) + " at " + Quoted(place.node));
    const auto text = [&](const ordered_json& j, const char* key) { return j.contains(key) && j[key].is_string() ? j[key].get<std::string>() : ""; };
    if (place.when == When::ANSWER) what = "when the player answers " + Quoted(text(t.entry[at], "text"));
    else what += text(t.entry, "name").empty() ? "NPC " + owner.id : text(t.entry, "name");
    const ordered_json step = StepFor(id, place.onlyIf);
    for (const auto& other : StepsIn(t.entry, owner.pointer))
        if (json::parse(other.dump()) == json::parse(step.dump())) return Refused("that leads to " + Quoted(id) + " already");
    std::string out, error;
    const bool done = AddStep(t, owner.pointer, step, out, error);
    return Made(t, "the ending " + Quoted(id) + " comes " + what, done, out, error);
}

std::vector<Found> Places(const std::string& root, const StoryIndex& index, const std::string& id) {
    std::vector<Found> places;
    const std::set<std::string> over = GameOvers(root);
    for (const auto& use : index.Of("ending", id)) {
        Found f;
        f.where = use.where;
        f.label = use.label;
        f.live = use.live;
        const auto spot = SpotOf(use.where);
        const Target t = Find(root, use.where);
        if (!spot || !t.error.empty()) {
            places.push_back(f);
            continue;
        }
        f.endedBy = EndedBefore(t.entry, use.where.pointer, id, over);
        if (use.where.kind == "npc" && t.entry.contains("dialogue") && t.entry["dialogue"].is_string()) {
            std::string talks;
            f.warpedAway = Read(root + "/data/dialogues.json", talks) && AlwaysWarps(DialogueGraph::Of(talks, t.entry["dialogue"].get<std::string>()));
        }
        const ordered_json steps = StepsIn(t.entry, spot->owner);
        const auto step = spot->step < steps.size() ? StepOf(steps[spot->step]) : std::nullopt;
        f.removable = step && step->ending == id;
        if (f.removable) f.place.onlyIf = step->onlyIf;
        if (use.where.kind == "npc") {
            f.known = f.removable;
            f.place.when = When::TALK;
            f.place.npc = std::stoi(use.where.id);
            f.movable = f.removable && std::count_if(steps.begin(), steps.end(), [](const ordered_json& s) { return StepOf(s).has_value(); }) > 1;
        } else if (use.where.kind == "dialogue") {
            f.known = f.removable && spot->parts.size() == 4 && f.place.onlyIf.is_null();
            f.place.when = When::ANSWER;
            f.place.dialogue = use.where.id;
            f.place.node = spot->parts[1];
            if (spot->parts.size() == 4) f.place.choice = std::stoul(spot->parts[3]);
        } else {
            for (const Event& event : EVENTS)
                if (t.entry.contains("on") && t.entry["on"] == event.on && t.entry.contains(event.field) && t.entry[event.field].is_string()) {
                    f.known = f.removable;
                    f.place.when = event.when;
                    f.place.name = t.entry[event.field].get<std::string>();
                }
            if (t.entry.contains("if") && !AsList(t.entry["if"]).empty()) {   // asked before the step's own
                ordered_json all = AsList(t.entry["if"]);
                for (const auto& c : AsList(f.place.onlyIf)) all.push_back(c);
                f.place.onlyIf = all;
            }
        }
        places.push_back(f);
    }
    return places;
}

Edit RemovePlace(const std::string& root, const std::string& id, const StoryRef& where) {
    const auto spot = SpotOf(where);
    const Target t = Find(root, where);
    if (!t.error.empty()) return Refused(t.error);
    const ordered_json steps = spot ? StepsIn(t.entry, spot->owner) : ordered_json::array();
    const auto step = spot && spot->step < steps.size() ? StepOf(steps[spot->step]) : std::nullopt;
    if (!step || step->ending != id) return Refused("the ending stands among other steps there (" + where.Text() + "): change it there");
    std::string out, error;
    bool done = false;
    if (steps.size() > 1) done = JsonEdit::RemoveItem(t.text, t.at + spot->owner + "/then", spot->step, out, error);
    else if (where.kind == "trigger") done = JsonEdit::Apply(t.text, {JsonEdit::Change::Remove("triggers", where.id)}, out, error);
    else done = JsonEdit::RemoveMember(t.text, t.at + spot->owner, "then", out, error);
    return Made(t, "took away a way to the ending " + Quoted(id), done, out, error);
}

bool CanWarp(const ordered_json& conversation) {
    if (conversation.is_object() && conversation.contains("warp") && conversation["warp"].is_string()) return true;
    return conversation.is_structured() && std::any_of(conversation.begin(), conversation.end(), [](const ordered_json& c) { return CanWarp(c); });
}

bool AlwaysWarps(const DialogueGraph& conversation) {
    const auto warps = [](const ordered_json& j) {   // a step under no "if"
        const ordered_json steps = j.is_object() && j.contains("then") ? AsList(j["then"]) : ordered_json::array();
        return std::any_of(steps.begin(), steps.end(), [](const ordered_json& s) { return s.is_object() && s.contains("warp"); });
    };
    std::vector<std::string> todo;
    for (const auto& a : conversation.arrows)
        if (a.kind == DialogueGraph::Arrow::Kind::START) todo.push_back(a.to);
    std::set<std::string> seen;
    bool warped = false;
    while (!todo.empty()) {
        const std::string name = todo.back();
        todo.pop_back();
        if (!seen.insert(name).second) continue;
        const DialogueGraph::Node* node = conversation.Find(name);
        if (!node) return false;
        const ordered_json& written = conversation.written["nodes"][name];
        if (warps(written)) {
            warped = true;
            continue;
        }
        bool asks = false;   // there is always an answer to pick
        for (size_t i = 0; i < node->choices.size(); ++i) {
            const DialogueGraph::Choice& c = node->choices[i];
            asks = asks || !c.when;
            if (warps(written["choices"][i])) warped = true;
            else if (c.to.empty()) return false;
            else todo.push_back(c.to);
        }
        for (const auto& [thing, to] : node->present) todo.push_back(to);
        if (asks) continue;
        if (node->to.empty()) return false;
        todo.push_back(node->to);
    }
    return warped;
}

Edit MovePlace(const std::string& root, const std::string& id, const StoryRef& where, int by) {
    const auto spot = where.kind == "npc" ? SpotOf(where) : std::nullopt;
    const Target t = Find(root, where);
    if (!t.error.empty()) return Refused(t.error);
    const ordered_json steps = spot ? StepsIn(t.entry, spot->owner) : ordered_json::array();
    const auto step = spot && spot->step < steps.size() ? StepOf(steps[spot->step]) : std::nullopt;
    if (!step || step->ending != id) return Refused("only an ending that stands on a person by itself is moved here");
    size_t to = spot->step;
    do to += static_cast<size_t>(by);   // before the first wraps round, past the end
    while (to < steps.size() && !StepOf(steps[to]));
    if (to >= steps.size()) return Refused("no other ending stands " + std::string(by < 0 ? "before" : "after") + " it there");
    std::string out, error;
    const bool done = JsonEdit::SwapItems(t.text, t.at + spot->owner + "/then", spot->step, to, out, error);
    return Made(t, "moved the ending " + Quoted(id), done, out, error);
}

}  // namespace EndingEditor
