#include "StoryEditor.hpp"

#include "Fields.hpp"
#include "JsonEdit.hpp"
#include "SafeFile.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <map>

namespace fs = std::filesystem;
using json = nlohmann::json;
using ordered_json = nlohmann::ordered_json;

namespace StoryEditor {

namespace {

std::string StoryPath(const std::string& root) { return root + "/data/story.json"; }
std::string TriggersPath(const std::string& root) { return root + "/data/triggers.json"; }

Edit Refused(std::string why) {
    Edit e;
    e.error = std::move(why);
    return e;
}

// Why `name` can't change hands now: an entry the game leaves out names it, where the index may not
// see it. "" if there is none.
std::string BrokenNaming(const StoryIndex& index, const std::string& topic, const std::string& name) {
    const std::string entry = index.BrokenNaming(topic, name);
    return entry.empty() ? "" : entry + " is broken and still names \"" + name + "\"; mend it first";
}

bool Exists(const std::string& path) {
    std::error_code ec;
    return fs::exists(fs::u8path(path), ec);
}

// A file's text; "" if it doesn't exist.
bool Read(const std::string& path, std::string& text) {
    text.clear();
    return !Exists(path) || SafeFile::Read(path, text);
}

std::string Escaped(const std::string& key) {   // a JSON pointer's token
    std::string out;
    for (char c : key) out += c == '~' ? "~0" : c == '/' ? "~1" : std::string(1, c);
    return out;
}

// A new data file: {"$schema": ... (if the schema is there), "<list>": [], ...}.
std::string NewFile(const std::string& root, const std::string& schema, const std::vector<std::string>& lists) {
    std::string text = "{\n";
    std::vector<std::string> lines;
    if (Exists(root + "/schemas/" + schema)) lines.push_back("  \"$schema\": \"../schemas/" + schema + "\"");
    for (const auto& l : lists) lines.push_back("  \"" + l + "\": []");
    for (size_t i = 0; i < lines.size(); ++i) text += lines[i] + (i + 1 < lines.size() ? ",\n" : "\n");
    return text + "}\n";
}

bool Empty(const ordered_json& v) {
    return v.is_null() || (v.is_string() && v.get<std::string>().empty()) || (v.is_array() && v.empty()) ||
           (v.is_object() && v.empty()) || (v.is_boolean() && !v.get<bool>());
}

// One file's change, as an Edit.
Edit One(const std::string& what, const std::string& path, const std::string& before, const std::string& after) {
    Edit e;
    e.what = what;
    if (before == after) e.error = what + ": nothing to change";
    else e.files.push_back({path, before, after});
    return e;
}

// The situations of a parsed story.json, by id.
std::map<std::string, json> SituationsOf(const json& story) {
    std::map<std::string, json> out;
    if (story.is_object() && story.contains("situations") && story["situations"].is_array())
        for (const auto& s : story["situations"])
            if (s.is_object() && s.contains("id") && s["id"].is_string()) out[s["id"].get<std::string>()] = s;
    return out;
}

std::vector<std::string> AfterOf(const json& situation) {
    std::vector<std::string> out;
    if (!situation.contains("after")) return out;
    const json& a = situation["after"];
    if (a.is_string()) out.push_back(a.get<std::string>());
    for (size_t i = 0; a.is_array() && i < a.size(); ++i)
        if (a[i].is_string()) out.push_back(a[i].get<std::string>());
    return out;
}

// The situations that come, directly or not, after `id`.
std::set<std::string> Later(const std::map<std::string, json>& situations, const std::string& id) {
    std::set<std::string> later;
    for (bool grew = true; grew;) {
        grew = false;
        for (const auto& [other, s] : situations) {
            if (later.count(other)) continue;
            for (const auto& before : AfterOf(s))
                if (before == id || later.count(before)) {
                    later.insert(other);
                    grew = true;
                    break;
                }
        }
    }
    return later;
}

// story.json's text and its flags object ensured: makes the file and "flags" if missing.
bool StoryWithFlags(const std::string& root, std::string& before, std::string& text, std::string& error) {
    if (!Read(StoryPath(root), before)) {
        error = "can't read story.json";
        return false;
    }
    text = before.empty() ? NewFile(root, "story.schema.json", {"situations"}) : before;
    const json parsed = json::parse(text, nullptr, false);
    if (!parsed.is_object()) {
        error = "story.json isn't valid JSON: fix it first";
        return false;
    }
    if (!parsed.contains("flags")) return JsonEdit::SetMember(text, "", "flags", ordered_json::object(), text, error);
    if (!parsed["flags"].is_object()) {
        error = "story.json: \"flags\" isn't an object";
        return false;
    }
    return true;
}

}  // namespace

bool IsName(const std::string& name) {
    return !name.empty() && std::all_of(name.begin(), name.end(), [](unsigned char c) { return std::isalnum(c) || c == '_'; });
}

std::string IdFrom(const std::string& title, const std::set<std::string>& taken) {
    std::string id;
    for (unsigned char c : title) {
        if (std::isalnum(c) && c < 128) id += static_cast<char>(std::tolower(c));
        else if (!id.empty() && id.back() != '_') id += '_';
    }
    while (!id.empty() && id.back() == '_') id.pop_back();
    if (id.size() > 40) id = id.substr(0, id.find_last_of('_', 40) == std::string::npos ? 40 : id.find_last_of('_', 40));
    if (id.empty()) id = "situation";
    if (std::isdigit(static_cast<unsigned char>(id[0]))) id = "s_" + id;
    std::string out = id;
    for (int n = 2; taken.count(out); ++n) out = id + "_" + std::to_string(n);
    return out;
}

Edit SetSituation(const std::string& root, const std::string& id, const std::string& field, const ordered_json& value) {
    static const std::set<std::string> fields{"title", "about", "quest", "ends", "after", "when"};
    if (!fields.count(field)) return Refused("a situation has no field \"" + field + "\" to change here");
    std::string before;
    if (!Read(StoryPath(root), before) || before.empty()) return Refused("there is no story.json");
    const json story = json::parse(before, nullptr, false);
    const auto situations = SituationsOf(story);
    if (!situations.count(id)) return Refused("story.json has no situation \"" + id + "\"");
    if (field == "quest" && !Empty(value)) {
        bool known = false;
        if (story.contains("quests") && story["quests"].is_array())
            for (const auto& q : story["quests"]) known = known || Fields(q).Text("id", "") == value.get<std::string>();
        if (!known) return Refused("story.json has no quest \"" + value.get<std::string>() + "\"");
    }
    if (field == "after" && value.is_array()) {
        const std::set<std::string> later = Later(situations, id);
        for (const auto& a : value) {
            const std::string other = a.is_string() ? a.get<std::string>() : "";
            if (!situations.count(other)) return Refused("story.json has no situation \"" + other + "\"");
            if (other == id || later.count(other))
                return Refused("\"" + other + "\" comes after \"" + id + "\" already: it can't also come before it");
        }
    }
    if (field == "when" && !value.is_null() && !value.is_array()) return Refused("\"when\" is a list of conditions");
    std::string after, error;
    const JsonEdit::Change change = Empty(value) ? JsonEdit::Change::Remove("situations", id, field)
                                                 : JsonEdit::Change::Set("situations", id, field, value);
    if (!JsonEdit::Apply(before, {change}, after, error)) return Refused("story.json: " + error);
    const std::string what = field == "when" ? "changed when \"" + id + "\" is reached"
                             : field == "after" ? "changed what \"" + id + "\" comes after"
                                                : "changed the " + field + " of \"" + id + "\"";
    return One(what, StoryPath(root), before, after);
}

Edit NewSituation(const std::string& root, const std::string& title, const std::string& quest, const std::string& after,
                  std::string* id) {
    if (title.empty()) return Refused("a new situation needs a title");
    std::string before;
    if (!Read(StoryPath(root), before)) return Refused("can't read story.json");
    const std::string text = before.empty() ? NewFile(root, "story.schema.json", {"situations"}) : before;
    const json story = json::parse(text, nullptr, false);
    if (!story.is_object()) return Refused("story.json isn't valid JSON: fix it first");
    const auto situations = SituationsOf(story);
    if (!after.empty() && !situations.count(after)) return Refused("story.json has no situation \"" + after + "\"");
    std::set<std::string> taken;
    for (const auto& [s, entry] : situations) taken.insert(s);
    const std::string made = IdFrom(title, taken);
    ordered_json entry = {{"id", made}};
    if (!quest.empty()) entry["quest"] = quest;
    entry["title"] = title;
    if (!after.empty()) entry["after"] = ordered_json::array({after});
    std::string out = text, error;
    if (!story.contains("situations") && !JsonEdit::SetMember(out, "", "situations", ordered_json::array(), out, error))
        return Refused("story.json: " + error);
    if (!JsonEdit::Apply(out, {JsonEdit::Change::Insert("situations", entry, after.empty() ? json() : json(after))}, out, error))
        return Refused("story.json: " + error);
    if (id) *id = made;
    return One("new situation \"" + title + "\" (" + made + ")", StoryPath(root), before, out);
}

Edit RemoveSituation(const std::string& root, const StoryIndex& index, const std::string& id) {
    // Its own entry and others' "after" go with it; anything else that names it must change first.
    for (const auto& use : index.Of("situation", id)) {
        const bool own = use.where.kind == "situation" && use.where.id == id && use.where.pointer.empty();
        const bool after = use.where.kind == "situation" && use.where.pointer.rfind("/after", 0) == 0;
        if (!own && !after)
            return Refused("\"" + id + "\" is still named by " + use.label + " (" + use.where.Text() + "): change that first");
    }
    if (const std::string broken = BrokenNaming(index, "situation", id); !broken.empty()) return Refused(broken);
    std::string before;
    if (!Read(StoryPath(root), before) || before.empty()) return Refused("there is no story.json");
    const json story = json::parse(before, nullptr, false);
    const auto situations = SituationsOf(story);
    if (!situations.count(id)) return Refused("story.json has no situation \"" + id + "\"");
    std::vector<JsonEdit::Change> changes{JsonEdit::Change::Remove("situations", id)};
    for (const auto& [other, s] : situations) {
        if (other == id) continue;
        std::vector<std::string> list = AfterOf(s);
        if (std::find(list.begin(), list.end(), id) == list.end()) continue;
        list.erase(std::remove(list.begin(), list.end(), id), list.end());
        changes.push_back(list.empty() ? JsonEdit::Change::Remove("situations", other, "after")
                                       : JsonEdit::Change::Set("situations", other, "after", list));
    }
    std::string after, error;
    if (!JsonEdit::Apply(before, changes, after, error)) return Refused("story.json: " + error);
    if (story.contains("flags") && story["flags"].is_object())
        for (const auto& [name, f] : story["flags"].items())
            if (Fields(f).Text("situation", "") == id &&
                !JsonEdit::RemoveMember(after, "/flags/" + Escaped(name), "situation", after, error))
                return Refused("story.json: " + error);
    return One("took away the situation \"" + id + "\"", StoryPath(root), before, after);
}

std::vector<std::string> PossibleBefore(const std::string& root, const std::string& id) {
    std::string text;
    if (!Read(StoryPath(root), text) || text.empty()) return {};
    const json story = json::parse(text, nullptr, false);
    const auto situations = SituationsOf(story);
    const auto it = situations.find(id);
    if (it == situations.end()) return {};
    std::set<std::string> no = Later(situations, id);
    no.insert(id);
    for (const auto& a : AfterOf(it->second)) no.insert(a);
    std::vector<std::string> out;
    for (const auto& s : story["situations"])
        if (s.is_object() && s.contains("id") && s["id"].is_string() && !no.count(s["id"].get<std::string>()))
            out.push_back(s["id"].get<std::string>());
    return out;
}

std::vector<ordered_json> ReachedTriggers(const std::string& root, const std::string& situation) {
    std::string text;
    if (!Read(TriggersPath(root), text) || text.empty()) return {};
    const ordered_json file = ordered_json::parse(text, nullptr, false);
    std::vector<ordered_json> out;
    if (file.is_object() && file.contains("triggers") && file["triggers"].is_array())
        for (const auto& t : file["triggers"])
            if (Fields(t).Text("on", "") == "SituationReached" && Fields(t).Text("situation", "") == situation &&
                t.contains("id") && t["id"].is_string())
                out.push_back(t);
    return out;
}

namespace {

// Adds to triggers.json's `text` a trigger waiting for `situation` that does `then`.
bool AddReachedTrigger(const std::string& root, std::string& text, const std::string& situation, const ordered_json& then,
                       std::string& made, std::string& error) {
    if (text.empty()) text = NewFile(root, "triggers.schema.json", {"triggers"});
    const json file = json::parse(text, nullptr, false);
    if (!file.is_object()) {
        error = "triggers.json isn't valid JSON: fix it first";
        return false;
    }
    std::set<std::string> taken;
    if (file.contains("triggers") && file["triggers"].is_array())
        for (const auto& t : file["triggers"])
            if (t.is_object() && t.contains("id") && t["id"].is_string()) taken.insert(t["id"].get<std::string>());
    made = IdFrom(situation + "_reached", taken);
    const ordered_json entry = {{"id", made}, {"on", "SituationReached"}, {"situation", situation}, {"then", then}};
    if (!file.contains("triggers") && !JsonEdit::SetMember(text, "", "triggers", ordered_json::array(), text, error))
        return false;
    return JsonEdit::Apply(text, {JsonEdit::Change::Insert("triggers", entry)}, text, error);
}

// A conditions or effects value with one more entry ("when" or "then" as written; none = []).
ordered_json With(const ordered_json& value, const ordered_json& more) {
    ordered_json list = value.is_array() ? value : value.is_null() ? ordered_json::array() : ordered_json::array({value});
    list.push_back(more);
    return list;
}

}  // namespace

Edit NewReachedTrigger(const std::string& root, const std::string& situation, std::string* id) {
    std::string before;
    if (!Read(TriggersPath(root), before)) return Refused("can't read triggers.json");
    std::string text = before, made, error;
    if (!AddReachedTrigger(root, text, situation, ordered_json::array(), made, error)) return Refused("triggers.json: " + error);
    if (id) *id = made;
    return One("new trigger \"" + made + "\": when \"" + situation + "\" is reached", TriggersPath(root), before, text);
}

Edit SetTrigger(const std::string& root, const std::string& id, const std::string& field, const ordered_json& value) {
    if (field != "if" && field != "then" && field != "once") return Refused("a trigger's \"" + field + "\" isn't changed here");
    std::string before;
    if (!Read(TriggersPath(root), before) || before.empty()) return Refused("there is no triggers.json");
    const bool remove = field != "then" && Empty(value);
    std::string after, error;
    const JsonEdit::Change change = remove ? JsonEdit::Change::Remove("triggers", id, field)
                                           : JsonEdit::Change::Set("triggers", id, field, value.is_null() ? ordered_json::array() : value);
    if (!JsonEdit::Apply(before, {change}, after, error)) return Refused("triggers.json: " + error);
    return One("changed the " + field + " of the trigger \"" + id + "\"", TriggersPath(root), before, after);
}

Edit SetFlag(const std::string& root, const std::string& name, const std::string& about, const std::string& situation) {
    if (!IsName(name)) return Refused("a flag's name is letters, digits and _");
    std::string before, text, error;
    if (!StoryWithFlags(root, before, text, error)) return Refused(error);
    const json story = json::parse(text);
    if (!situation.empty() && !SituationsOf(story).count(situation))
        return Refused("story.json has no situation \"" + situation + "\"");
    const json& flags = story["flags"];
    const bool known = flags.contains(name);
    ordered_json entry = ordered_json::object();
    if (!about.empty()) entry["about"] = about;
    if (!situation.empty()) entry["situation"] = situation;
    if (known && flags[name].is_object() && flags[name].contains("was")) entry["was"] = ordered_json::parse(flags[name]["was"].dump());
    if (!JsonEdit::SetMember(text, "/flags", name, entry, text, error)) return Refused("story.json: " + error);
    return One((known ? "changed the flag \"" : "new flag \"") + name + "\"", StoryPath(root), before, text);
}

Edit NewFlag(const std::string& root, const StoryIndex& index, const std::string& name, const std::string& about,
             const std::string& situation, FirstUse use) {
    if (!IsName(name)) return Refused("a flag's name is letters, digits and _");
    if (!index.Of("flag", name).empty()) return Refused("there is a flag \"" + name + "\" already");
    if (const std::string broken = BrokenNaming(index, "flag", name); !broken.empty()) return Refused(broken);
    if (use != FirstUse::NONE && situation.empty()) return Refused("which situation sets it or waits for it?");
    Edit edit = SetFlag(root, name, about, situation);   // the registry entry
    if (!edit.Ok()) return edit;
    if (edit.what.rfind("new flag", 0) != 0) return Refused("there is a flag \"" + name + "\" already");
    std::string error;
    if (use == FirstUse::WAITED_FOR) {   // story.json again: its "when"
        std::string& text = edit.files[0].after;
        const ordered_json story = ordered_json::parse(text);
        ordered_json when;
        for (const auto& s : story["situations"])
            if (Fields(s).Text("id", "") == situation) when = s.value("when", ordered_json());
        if (!JsonEdit::Apply(text, {JsonEdit::Change::Set("situations", situation, "when", With(when, ordered_json{{"flag", name}}))}, text,
                             error))
            return Refused("story.json: " + error);
        edit.what += ", which \"" + situation + "\" waits for";
    } else if (use == FirstUse::SET_WHEN_REACHED) {   // the first trigger waiting for it, or a new one
        std::string before;
        if (!Read(TriggersPath(root), before)) return Refused("can't read triggers.json");
        std::string text = before;
        const ordered_json effect = {{"set_flag", name}};
        auto triggers = ReachedTriggers(root, situation);   // of those the game keeps
        triggers.erase(std::remove_if(triggers.begin(), triggers.end(),
                                      [&](const ordered_json& t) {
                                          const auto& kept = index.Triggers();
                                          return std::none_of(kept.begin(), kept.end(), [&](const auto& k) { return t["id"] == k.id; });
                                      }),
                       triggers.end());
        if (triggers.empty()) {
            std::string made;
            if (!AddReachedTrigger(root, text, situation, ordered_json::array({effect}), made, error))
                return Refused("triggers.json: " + error);
        } else {
            const ordered_json& first = triggers.front();
            const auto change = JsonEdit::Change::Set("triggers", first["id"].get<std::string>(), "then",
                                                      With(first.value("then", ordered_json()), effect));
            if (!JsonEdit::Apply(text, {change}, text, error)) return Refused("triggers.json: " + error);
        }
        edit.files.push_back({TriggersPath(root), before, text});
        edit.what += ", set when \"" + situation + "\" is reached";
    }
    return edit;
}

Edit RenameFlag(const std::string& root, const StoryIndex& index, const std::string& from, const std::string& to) {
    if (!IsName(to)) return Refused("a flag's name is letters, digits and _");
    if (to == from) return Refused("that is its name already");
    std::string storyBefore, story, error;
    if (!Read(StoryPath(root), storyBefore)) return Refused("can't read story.json");
    const json parsedStory = storyBefore.empty() ? json::object() : json::parse(storyBefore, nullptr, false);
    if (!parsedStory.is_object()) return Refused("story.json isn't valid JSON: fix it first");
    const json flags = parsedStory.value("flags", json::object());
    if (!index.Of("flag", to).empty() || (flags.is_object() && flags.contains(to)))
        return Refused("there is a flag \"" + to + "\" already");
    if (flags.is_object())
        for (const auto& [name, f] : flags.items())
            if (f.is_object() && f.contains("was") && f["was"].is_array() &&
                std::find(f["was"].begin(), f["was"].end(), json(to)) != f["was"].end())
                return Refused("\"" + to + "\" was the name of \"" + name + "\": saves made then would mix the two");
    for (const auto& name : {from, to})
        if (const std::string broken = BrokenNaming(index, "flag", name); !broken.empty()) return Refused(broken);
    const auto uses = index.Of("flag", from);
    if (uses.empty() && !(flags.is_object() && flags.contains(from))) return Refused("nothing names the flag \"" + from + "\"");

    // Each file's places, in the order of the file's name.
    std::map<std::string, std::set<std::string>> places;
    for (const auto& use : uses) {
        const auto place = use.where.Resolve(root);
        if (!place) return Refused("can't find " + use.where.Text() + " to change it");
        if (place->file.size() < 5 || place->file.compare(place->file.size() - 5, 5, ".json") != 0)
            return Refused(use.where.Text() + " isn't in a JSON file");
        if (place->file == "data/story.json" && place->pointer.rfind("/flags/", 0) == 0) continue;   // the registry: below
        places[place->file].insert(place->pointer);
    }
    Edit edit;
    size_t changed = 0;
    for (const auto& [file, pointers] : places) {
        const std::string path = root + "/" + file;
        std::string before;
        if (!Read(path, before) || before.empty()) return Refused("can't read " + file);
        std::string text = before;
        std::string previous;   // a place inside the last one changed was changed with it
        for (const auto& pointer : pointers) {
            if (!previous.empty() && pointer.rfind(previous + "/", 0) == 0) continue;
            if (!JsonEdit::ReplaceString(text, pointer, from, to, text, error)) return Refused(file + ": " + error);
            previous = pointer;
            ++changed;
        }
        if (file == "data/story.json") story = text;   // the registry is changed in the same text
        else edit.files.push_back({path, before, text});
    }
    // The registry: the entry under its new name, with the old one in "was".
    std::string base;
    if (!story.empty()) {
        base = story;
    } else if (!StoryWithFlags(root, storyBefore, base, error)) {
        return Refused(error);
    }
    if (json::parse(base).value("flags", json()).is_null() && !JsonEdit::SetMember(base, "", "flags", ordered_json::object(), base, error))
        return Refused("story.json: " + error);
    const json now = json::parse(base);
    if (now["flags"].contains(from)) {
        if (!JsonEdit::RenameMember(base, "/flags", from, to, base, error)) return Refused("story.json: " + error);
        ordered_json was = ordered_json::array();
        const json& entry = now["flags"][from];
        if (entry.is_object() && entry.contains("was") && entry["was"].is_array()) was = ordered_json::parse(entry["was"].dump());
        was.push_back(from);
        if (!entry.is_object()) return Refused("story.json: flags: \"" + from + "\" isn't an object");
        if (!JsonEdit::SetMember(base, "/flags/" + Escaped(to), "was", was, base, error)) return Refused("story.json: " + error);
    } else if (!JsonEdit::SetMember(base, "/flags", to, ordered_json{{"was", ordered_json::array({from})}}, base, error)) {
        return Refused("story.json: " + error);
    }
    edit.files.push_back({StoryPath(root), storyBefore, base});
    std::sort(edit.files.begin(), edit.files.end(), [](const FileChange& a, const FileChange& b) { return a.path < b.path; });
    edit.what = "renamed the flag \"" + from + "\" to \"" + to + "\" (" + std::to_string(changed) + " place" +
                (changed == 1 ? "" : "s") + " in " + std::to_string(edit.files.size()) + " file" +
                (edit.files.size() == 1 ? "" : "s") + "; saves made before carry over)";
    return edit;
}

}  // namespace StoryEditor
