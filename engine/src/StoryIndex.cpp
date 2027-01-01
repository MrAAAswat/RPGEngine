#include "StoryIndex.hpp"

#include "ContentTools.hpp"
#include "Dialogue.hpp"
#include "Fields.hpp"
#include "GameDefinition.hpp"
#include "MapGrid.hpp"
#include "NpcRules.hpp"
#include "Story.hpp"
#include "Triggers.hpp"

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

std::string AsText(const json& v) { return v.is_string() ? v.get<std::string>() : v.dump(); }

std::string Joined(const std::vector<std::string>& v) {
    std::string s;
    for (const auto& e : v) s += (s.empty() ? "" : "; ") + e;
    return s;
}

// Whether `name` stands as a text in `j`, outside the places `known`.
bool Holds(const json& j, const StoryRef& at, const std::string& name, const std::set<std::string>& known) {
    if (known.count(at.pointer)) return false;
    if (j.is_string()) return j.get<std::string>() == name;
    if (j.is_array())
        for (size_t i = 0; i < j.size(); ++i)
            if (Holds(j[i], at.Child(i), name, known)) return true;
    if (j.is_object())
        for (const auto& [key, value] : j.items())
            if (Holds(value, at.Child(key), name, known)) return true;
    return false;
}

std::string Nth(const char* list, size_t i) { return std::string(list) + "[" + std::to_string(i) + "]"; }

}  // namespace

StoryIndex::StoryIndex(const Rules& rules, std::string presentTopic) : m_Rules(rules), m_PresentTopic(std::move(presentTopic)) {}

void StoryIndex::Add(const std::string& topic, const std::string& name, Use use, const StoryRef& where, const std::string& label,
                     bool live) {
    m_Things[{topic, name}].push_back({use, where, label, live});
}

void StoryIndex::AddBroken(const std::string& file, const std::string& what, const StoryRef& where, const json& entry) {
    m_Broken.push_back({file + ": " + what, where, entry});
}

std::string StoryIndex::BrokenNaming(const std::string& topic, const std::string& name) const {
    for (const auto& b : m_Broken) {
        std::set<std::string> known{b.where.pointer + "/id"};
        if (!b.where.kind.empty())
            for (const auto& use : Of(topic, name))
                if (use.where.kind == b.where.kind && use.where.id == b.where.id && !use.where.pointer.empty())
                    known.insert(use.where.pointer);
        if (Holds(b.entry, b.where, name, known)) return b.label;
    }
    return "";
}

std::vector<std::string> StoryIndex::BrokenEntries() const {
    std::vector<std::string> labels;
    for (const auto& b : m_Broken) labels.push_back(b.label);
    return labels;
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
            const bool shop = key == "shop";
            const std::set<std::string> sold = shop ? CanBeBought(ReadShopItems(value)) : std::set<std::string>{};
            for (const auto& name : info->spec.NamesIn(value, info->topic))
                if (!shop || sold.count(name)) Add(info->topic, name, use, here, label, live);
        }
        if (key == "start_dialogue" && value.is_string()) m_Starts.push_back({value.get<std::string>(), here, label, live});
        if (key == "present" && value.is_object() && !m_PresentTopic.empty())
            for (const auto& [thing, node] : value.items())
                if (thing != "default") Add(m_PresentTopic, thing, Use::READS, here.Child(thing), label, live);
        Walk(value, here, label, live);
    }
}

void StoryIndex::ReadNpcs(const json& file, const std::map<int, std::vector<std::string>>& placed) {
    const json& npcs = ListIn(file, "npcs");
    std::set<int> ids;
    for (size_t i = 0; i < npcs.size(); ++i) {
        const json& npc = npcs[i];
        const Fields f(npc);   // the loaders have named what is wrong
        const auto id = f.Id();
        if (!id) {
            AddBroken("npcs.json", Nth("npcs", i), {}, npc);
            continue;
        }
        const StoryRef ref{"npc", std::to_string(*id), ""};
        const bool twice = !ids.insert(*id).second;
        if (twice || !CheckNpcs(json{{"npcs", json::array({npc})}}, m_Rules).empty())
            AddBroken("npcs.json", "NPC " + ref.id, twice ? StoryRef{} : ref, npc);
        const std::string name = f.Text("name", "");
        std::string label = "NPC " + std::to_string(*id) + (name.empty() ? "" : " " + name) + " (" + f.Text("texture", "?") + ")";
        const auto where = placed.find(*id);
        const bool live = where != placed.end();
        label += live ? " on " + Joined(where->second) : " [not on any map]";
        for (const char* field : {"visibleIf", "looks", "then"})
            if (npc.contains(field)) Walk(npc[field], ref.Child(field), label + " " + field, live);
        if (npc.contains("dialogue")) {
            if (npc["dialogue"].is_string())
                m_Starts.push_back({npc["dialogue"].get<std::string>(), ref.Child("dialogue"), label, live});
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
    const json& triggers = ListIn(file, "triggers");
    const std::vector<size_t> kept = ::Triggers::Kept(file, m_Rules);
    for (size_t i = 0; i < triggers.size(); ++i) {
        const json& trigger = triggers[i];
        const Fields f(trigger);
        if (!std::binary_search(kept.begin(), kept.end(), i)) {
            const std::string id = f.Text("id", "");
            AddBroken("triggers.json", id.empty() ? Nth("triggers", i) : "trigger \"" + id + "\"", {}, trigger);
            continue;
        }
        Trigger t;
        t.id = f.Text("id", "");
        t.on = f.Text("on", "");
        t.once = f.Bool("once", false);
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

void StoryIndex::ReadStory(const json& file) {
    std::vector<std::string> errors;
    Story().Define(file, m_Rules, errors);
    const auto wrong = [&](const std::string& label) {
        return std::any_of(errors.begin(), errors.end(), [&](const std::string& e) { return e.rfind("story.json: " + label + ":", 0) == 0; });
    };
    const json& situations = ListIn(file, "situations");
    std::set<std::string> ids;
    for (size_t i = 0; i < situations.size(); ++i) {
        const json& s = situations[i];
        const std::string id = Fields(s).Text("id", "");
        if (id.empty()) {
            AddBroken("story.json", Nth("situations", i), {}, s);
            continue;
        }
        const StoryRef ref{"situation", id, ""};
        const std::string label = "situation \"" + id + "\"";
        const bool twice = !ids.insert(id).second;
        if (twice || wrong(label)) AddBroken("story.json", label, twice ? StoryRef{} : ref, s);
        Add("situation", id, Use::SETS, ref, "story.json");   // reached when its "when" holds
        const json after = s.value("after", json());
        const std::vector<std::string> before = ArgSpec::Names("situation").NamesIn(after, "situation");
        for (size_t a = 0; a < before.size(); ++a) {
            const StoryRef at = after.is_array() ? ref.Child("after").Child(a) : ref.Child("after");
            Add("situation", before[a], Use::READS, at, label + " after");
        }
        if (s.contains("when")) Walk(s["when"], ref.Child("when"), label + " when");
    }

    // What the endings' pages ask about.
    const json& endings = ListIn(file, "endings");
    ids.clear();
    for (size_t i = 0; i < endings.size(); ++i) {
        const json& e = endings[i];
        const std::string id = Fields(e).Text("id", "");
        if (id.empty()) {
            AddBroken("story.json", Nth("endings", i), {}, e);
            continue;
        }
        const StoryRef ref{"ending", id, ""};
        const std::string label = "ending \"" + id + "\"";
        const bool twice = !ids.insert(id).second;
        if (twice || wrong(label)) AddBroken("story.json", label, twice ? StoryRef{} : ref, e);
        const json& pages = ListIn(e, "pages");
        for (size_t p = 0; p < pages.size(); ++p)
            if (pages[p].is_object() && pages[p].contains("if"))
                Walk(pages[p]["if"], ref.Child("pages").Child(p).Child("if"), label + " page " + std::to_string(p + 1));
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
    const json& trees = ListIn(dialogues, "dialogues");
    DialogueLibrary alone;   // reads one tree at a time, to say whether it is broken
    if (!m_PresentTopic.empty()) {
        Presentables any;   // (whether the things shown exist is for the content checks)
        any.list = [](const GameContext&) { return std::vector<std::pair<std::string, std::string>>(); };
        alone.SetPresentables(std::move(any));
    }
    std::set<std::string> ids;
    for (size_t i = 0; i < trees.size(); ++i) {
        const json& dialogue = trees[i];
        const std::string id = Fields(dialogue).Text("id", ""), label = "dialogue \"" + id + "\"";
        if (id.empty()) {
            AddBroken("dialogues.json", Nth("dialogues", i), {}, dialogue);
            continue;
        }
        const StoryRef ref{"dialogue", id, ""};
        const bool twice = !ids.insert(id).second;
        std::vector<std::string> errors;
        if (!twice) alone.Define(json{{"dialogues", json::array({dialogue})}}, m_Rules, errors);
        if (twice || !errors.empty()) AddBroken("dialogues.json", label, twice ? StoryRef{} : ref, dialogue);
        Walk(dialogue, ref, label);
    }
    ReadTriggers(ReadFile(root + "/data/triggers.json"));
    ReadStory(ReadFile(root + "/data/story.json"));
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
