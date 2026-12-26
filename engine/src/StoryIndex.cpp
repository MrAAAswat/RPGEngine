#include "StoryIndex.hpp"

#include "ContentTools.hpp"
#include "Fields.hpp"
#include "GameDefinition.hpp"
#include "MapGrid.hpp"

#include <algorithm>
#include <fstream>

using json = nlohmann::json;

namespace {

json ReadFile(const std::string& path) {
    std::ifstream in(path);
    if (!in) return json();
    return json::parse(in, nullptr, false);
}

// A reference into `file`: keep the file in a variable, not a temporary.
const json& ListIn(const json& file, const char* key) {
    static const json none = json::array();
    return file.is_object() && file.contains(key) && file[key].is_array() ? file[key] : none;
}

// The names an argument mentions: "x", ["x", "y"] or {"item": "x", ...}.
std::vector<std::string> NamesIn(const json& arg) {
    std::vector<std::string> names;
    if (arg.is_string()) names.push_back(arg.get<std::string>());
    else if (arg.is_array()) {
        for (const auto& a : arg)
            if (a.is_string()) names.push_back(a.get<std::string>());
    } else if (arg.is_object() && arg.contains("item") && arg["item"].is_string())
        names.push_back(arg["item"].get<std::string>());
    return names;
}

std::string AsText(const json& v) { return v.is_string() ? v.get<std::string>() : v.dump(); }

std::string Joined(const std::vector<std::string>& v) {
    std::string s;
    for (const auto& e : v) s += (s.empty() ? "" : "; ") + e;
    return s;
}

}  // namespace

StoryIndex::StoryIndex(const Rules& rules, std::string presentTopic) : m_Rules(rules), m_PresentTopic(std::move(presentTopic)) {}

void StoryIndex::Add(const std::string& topic, const std::string& name, Use use, const StoryRef& where, const std::string& label,
                     bool live) {
    m_Things[{topic, name}].push_back({use, where, label, live});
}

void StoryIndex::Walk(const json& j, const StoryRef& at, const std::string& label, bool live) {
    if (j.is_array()) {
        for (size_t i = 0; i < j.size(); ++i) Walk(j[i], at.Child(i), label, live);
        return;
    }
    if (!j.is_object()) return;
    for (const auto& [key, value] : j.items()) {
        const StoryRef here = at.Child(key);
        if (const KindInfo* info = m_Rules.Info(key); info && !info->topic.empty() && info->use != KindInfo::Use::NONE) {
            const Use use = info->use == KindInfo::Use::READS ? Use::READS
                            : info->use == KindInfo::Use::SETS ? Use::SETS
                                                               : Use::CLEARS;
            for (const auto& name : NamesIn(value)) Add(info->topic, name, use, here, label, live);
        }
        if (key == "start_dialogue" && value.is_string()) m_Starts.push_back({value.get<std::string>(), here, label});
        if (key == "present" && value.is_object() && !m_PresentTopic.empty())
            for (const auto& [thing, node] : value.items())
                if (thing != "default") Add(m_PresentTopic, thing, Use::READS, here.Child(thing), label, live);
        Walk(value, here, label, live);
    }
}

void StoryIndex::ReadNpcs(const json& file, const std::map<int, std::vector<std::string>>& placed) {
    for (const auto& npc : ListIn(file, "npcs")) {
        const Fields f(npc);   // the loaders have named what is wrong
        const auto id = f.Id();
        if (!id) continue;
        const StoryRef ref{"npc", std::to_string(*id), ""};
        const std::string name = f.Text("name", "");
        std::string label = "NPC " + std::to_string(*id) + (name.empty() ? "" : " " + name) + " (" + f.Text("texture", "?") + ")";
        const auto where = placed.find(*id);
        const bool live = where != placed.end();
        label += live ? " on " + Joined(where->second) : " [not on any map]";
        for (const char* field : {"visibleIf", "looks", "then"})
            if (npc.contains(field)) Walk(npc[field], ref.Child(field), label + " " + field, live);
        if (npc.contains("dialogue")) {
            if (npc["dialogue"].is_string())
                m_Starts.push_back({npc["dialogue"].get<std::string>(), ref.Child("dialogue"), label});
            else
                Walk(npc["dialogue"], ref.Child("dialogue"), label + " dialogue", live);
        }
        // The game sets flagOnInteract only after an NPC that can see walks up to the player.
        const std::string walkUp = f.Text("flagOnInteract", "");
        if (walkUp.empty()) continue;
        if (f.Whole("sightRange", 0) > 0)
            Add("flag", walkUp, Use::SETS, ref.Child("flagOnInteract"), label + " flagOnInteract", live);
        else
            m_Idle.push_back({ref.Child("flagOnInteract"), label,
                              "flagOnInteract \"" + walkUp + "\" without sightRange: the game never sets it"});
    }
}

void StoryIndex::ReadTriggers(const json& file) {
    const auto topics = m_Rules.Topics();
    for (const auto& trigger : ListIn(file, "triggers")) {
        std::vector<std::string> wrong;   // Triggers::Define has named it, and left the trigger out
        const Fields f(trigger, "", wrong);
        Trigger t;
        t.id = f.Text("id", "?");
        t.on = f.Text("on", "");
        t.once = f.Bool("once", false);
        if (!trigger.is_object() || !wrong.empty()) continue;
        t.where = {"trigger", t.id, ""};
        const std::string label = "trigger \"" + t.id + "\"";
        if (const auto* fields = m_Rules.EventFields(t.on))
            for (const auto& field : *fields) {
                if (!trigger.contains(field)) continue;
                t.fields.emplace_back(field, AsText(trigger[field]));
                // "on": "FlagChanged", "flag": "x" reads the flag x.
                if (trigger[field].is_string() && std::binary_search(topics.begin(), topics.end(), field))
                    Add(field, trigger[field].get<std::string>(), Use::READS, t.where.Child(field), label + " on " + t.on);
            }
        if (trigger.contains("if")) Walk(trigger["if"], t.where.Child("if"), label + " if");
        if (trigger.contains("then")) Walk(trigger["then"], t.where.Child("then"), label + " then");
        m_Triggers.push_back(std::move(t));
    }
}

void StoryIndex::ReadSituations(const json& file) {
    for (const auto& s : ListIn(file, "situations")) {
        if (!s.is_object() || !s.contains("id") || !s["id"].is_string()) continue;
        const std::string id = s["id"].get<std::string>();
        const StoryRef ref{"situation", id, ""};
        const std::string label = "situation \"" + id + "\"";
        Add("situation", id, Use::SETS, ref, "story.json");   // reached when its "when" holds
        const json after = s.value("after", json());
        const std::vector<std::string> before = NamesIn(after);
        for (size_t i = 0; i < before.size(); ++i) {
            const StoryRef at = after.is_array() ? ref.Child("after").Child(i) : ref.Child("after");
            Add("situation", before[i], Use::READS, at, label + " after");
        }
        if (s.contains("when")) Walk(s["when"], ref.Child("when"), label + " when");
    }
}

void StoryIndex::Read(const std::string& root, const GameDefinition* game) {
    // Where each id stands, and the items lying on the maps.
    std::map<int, std::string> itemIds;
    const json items = ReadFile(root + "/data/items.json"), dialogues = ReadFile(root + "/data/dialogues.json");
    for (const auto& item : ListIn(items, "items"))
        if (const auto id = Fields(item).Id()) itemIds[*id] = Fields(item).Text("name", "?");
    std::map<int, std::vector<std::string>> placed;
    for (const auto& map : ContentTools::MapNames(root)) {
        const MapLayer props = MapGrid::LoadCsv(root + "/maps/" + map + "_props.csv");
        for (size_t y = 0; y < props.size(); ++y)
            for (size_t x = 0; x < props[y].size(); ++x) {
                auto& maps = placed[props[y][x]];
                if (maps.empty() || maps.back() != map) maps.push_back(map);
                if (const auto it = itemIds.find(props[y][x]); it != itemIds.end())
                    Add("item", it->second, Use::SETS, StoryRef{"map", map, ""}.Child(y).Child(x),
                        "lying on " + map + " (" + std::to_string(x) + ", " + std::to_string(y) + ")");
            }
    }
    ReadNpcs(ReadFile(root + "/data/npcs.json"), placed);
    for (const auto& dialogue : ListIn(dialogues, "dialogues")) {
        const std::string id = Fields(dialogue).Text("id", "");
        if (id.empty()) continue;
        Walk(dialogue, {"dialogue", id, ""}, "dialogue \"" + id + "\"");
    }
    ReadTriggers(ReadFile(root + "/data/triggers.json"));
    ReadSituations(ReadFile(root + "/data/story.json"));
    if (game) game->AddStoryUses(m_Rules, *this, root);
}

std::vector<StoryIndex::Entry> StoryIndex::Of(const std::string& topic, const std::string& name) const {
    const auto it = m_Things.find({topic, name});
    return it == m_Things.end() ? std::vector<Entry>{} : it->second;
}

std::set<std::string> StoryIndex::Names(const std::string& topic) const {
    std::set<std::string> names;
    for (const auto& [key, uses] : m_Things)
        if (key.first == topic) names.insert(key.second);
    return names;
}

bool StoryIndex::Readable(const std::string& topic) const {
    if (topic == m_PresentTopic) return true;
    for (const auto& kinds : {m_Rules.ConditionKinds(), m_Rules.EffectKinds()})
        for (const auto& kind : kinds)
            if (const KindInfo* info = m_Rules.Info(kind); info && info->topic == topic && info->use == KindInfo::Use::READS)
                return true;
    for (const auto& type : m_Rules.EventTypes())
        if (const auto* fields = m_Rules.EventFields(type); fields && std::count(fields->begin(), fields->end(), topic))
            return true;
    return false;
}
