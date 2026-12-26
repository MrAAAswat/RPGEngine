#include "StoryReach.hpp"

#include "ContentTools.hpp"
#include "Fields.hpp"
#include "MapGrid.hpp"
#include "Triggers.hpp"
#include "Zones.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>

using json = nlohmann::json;

namespace {

json ReadFile(const std::string& root, const std::string& file) {   // null if it can't be read: other checks say why
    std::ifstream in(std::filesystem::u8path(root + "/data/" + file), std::ios::binary);
    return in ? json::parse(in, nullptr, false) : json();
}

json ReadList(const std::string& root, const std::string& file, const char* key) {
    const json j = ReadFile(root, file);
    return j.is_object() && j.contains(key) && j[key].is_array() ? j[key] : json::array();
}

std::string Text(const json& j) { return j.is_string() ? j.get<std::string>() : j.dump(); }

// Values of the wrong type are read as if they weren't there (Fields): the loaders name them.
class Search {
public:
    Search(const std::string& root, const Rules& rules, const std::string& presentTopic)
        : m_Root(root), m_PresentTopic(presentTopic), m_Rules(rules), m_Topics(rules.Topics()) {
        m_Npcs = ReadList(root, "npcs.json", "npcs");
        m_Dialogues = ReadList(root, "dialogues.json", "dialogues");
        const json triggers = ReadFile(root, "triggers.json");
        for (const size_t i : Triggers::Kept(triggers, rules)) m_Triggers.push_back(triggers["triggers"][i]);
        std::vector<std::string> errors;
        m_Zones.Define(ReadFile(root, "zones.json"), errors);
        m_Items = ReadList(root, "items.json", "items");
        m_Situations = ReadList(root, "story.json", "situations");
        for (const auto& s : m_Situations)
            if (s.is_object() && s.contains("id") && s["id"].is_string()) m_SituationIds.insert(s["id"].get<std::string>());
        m_Warps = ContentTools::ReadWarps(root, nullptr);
    }

    StoryReach Run(const std::string& start) {
        r.maps.insert(start);
        for (size_t before = 0; before != Size();) {
            before = Size();
            for (const auto& w : m_Warps)
                if (r.maps.count(w.from)) r.maps.insert(w.to);
            for (const auto& map : std::set<std::string>(r.maps)) Visit(map);
            for (const auto& t : m_Triggers)
                if (Fires(t) && Holds(t, "if")) Apply(t.value("then", json()));
            for (const auto& s : m_Situations) {   // story.json: once its "after" are reached and its "when" can hold
                if (!s.is_object() || !s.contains("id") || !s["id"].is_string() || !Holds(s, "when")) continue;
                const auto before = ArgSpec::Names("situation").NamesIn(s.value("after", json()), "situation");
                // One that names no situation is left out, as Story::Define does (and reports).
                if (std::all_of(before.begin(), before.end(), [&](const std::string& b) { return !m_SituationIds.count(b) || r.Got("situation", b); }))
                    r.got.insert({"situation", s["id"].get<std::string>()});
            }
        }
        return r;
    }

private:
    size_t Size() const { return r.maps.size() + r.dialogues.size() + r.npcs.size() + r.got.size() + m_Nodes.size(); }
    bool Holds(const json& j, const char* key) const { return !j.contains(key) || r.Possible(j[key], m_Rules); }

    void Visit(const std::string& map) {
        const auto it = m_Placed.find(map);
        if (it == m_Placed.end()) {
            std::set<int>& ids = m_Placed[map];
            for (const auto& row : MapGrid::LoadCsv(m_Root + "/maps/" + map + "_props.csv")) ids.insert(row.begin(), row.end());
        }
        const std::set<int>& ids = m_Placed[map];
        for (const auto& item : m_Items)
            if (const auto id = Fields(item).Id(); id && ids.count(*id)) r.got.insert({"item", Fields(item).Text("name", "")});
        for (const auto& npc : m_Npcs) {
            const Fields f(npc);
            const auto id = f.Id();
            if (!id || !ids.count(*id) || !Holds(npc, "visibleIf")) continue;
            r.npcs.insert(*id);
            if (const std::string flag = f.Text("flagOnInteract", ""); !flag.empty() && f.Whole("sightRange", 0) > 0) r.got.insert({"flag", flag});
            if (npc.contains("dialogue") && npc["dialogue"].is_string()) Talk(npc["dialogue"].get<std::string>());
            Apply(npc.value("then", json()));
        }
    }

    void Talk(const std::string& id) {
        r.dialogues.insert(id);
        for (const auto& d : m_Dialogues) {
            if (Fields(d).Text("id", "") != id || !d.contains("nodes")) continue;
            const json start = d.value("start", json());
            if (start.is_string()) Node(d, start.get<std::string>());
            if (start.is_array())
                for (const auto& s : start)
                    if (s.is_object() && Holds(s, "if")) Node(d, Fields(s).Text("node", ""));
        }
    }

    void Node(const json& dialogue, const std::string& name) {
        const std::string id = Fields(dialogue).Text("id", "") + "/" + name;
        if (!dialogue["nodes"].contains(name) || !dialogue["nodes"][name].is_object()) return;
        if (!m_Open.insert(id).second) return;   // already on the way
        m_Nodes.insert(id);
        const json& node = dialogue["nodes"][name];
        Apply(node.value("then", json()));
        for (const auto& c : node.value("choices", json::array()))
            if (c.is_object() && Holds(c, "if")) {
                Apply(c.value("then", json()));
                Node(dialogue, Fields(c).Text("goto", ""));
            }
        const json present = node.value("present", json::object());
        for (const auto& [thing, to] : present.items())
            if (thing == "default" || r.Got(m_PresentTopic, thing)) Node(dialogue, Text(to));
        Node(dialogue, Fields(node).Text("goto", ""));
        m_Open.erase(id);
    }

    void Apply(const json& effects) {
        if (effects.is_array())
            for (const auto& e : effects) Apply(e);
        if (!effects.is_object()) return;
        if (effects.contains("if")) {
            if (Holds(effects, "if")) Apply(effects.value("then", json()));
            Apply(effects.value("else", json()));
            return;
        }
        for (const auto& [kind, arg] : effects.items()) {
            if (const KindInfo* info = m_Rules.Info(kind); info && info->use == KindInfo::Use::SETS)
                for (const auto& name : info->spec.NamesIn(arg, info->topic)) r.got.insert({info->topic, name});
            if (kind == "start_dialogue" && arg.is_string() && !r.dialogues.count(arg.get<std::string>())) Talk(arg.get<std::string>());
            if (kind == "warp" && arg.is_string()) {
                std::istringstream in(arg.get<std::string>());
                if (std::string map; in >> map) r.maps.insert(map);
            }
        }
    }

    // Could the event it waits for happen? Fields it doesn't know are taken to match.
    bool Fires(const json& t) const {
        for (const auto& [field, value] : t.items()) {
            const std::string name = Text(value);
            if (field == "map" && !r.maps.count(name)) return false;
            if (field == "npc" && !(value.is_number_integer() && r.npcs.count(value.get<int>()))) return false;
            if (field == "dialogue" && !r.dialogues.count(name)) return false;
            if (std::binary_search(m_Topics.begin(), m_Topics.end(), field) && !r.Got(field, name)) return false;
            if (field == "zone" && std::none_of(m_Zones.All().begin(), m_Zones.All().end(),
                                                [&](const Zone& z) { return z.id == name && r.maps.count(z.map); }))
                return false;
        }
        return true;
    }

    const std::string m_Root, m_PresentTopic;
    const Rules& m_Rules;
    const std::vector<std::string> m_Topics;
    json m_Npcs, m_Dialogues, m_Items, m_Situations;
    std::vector<json> m_Triggers;   // those the game keeps, as its zones
    Zones m_Zones;
    std::set<std::string> m_SituationIds;
    std::vector<ContentTools::Warp> m_Warps;
    std::map<std::string, std::set<int>> m_Placed;   // map -> ids on its props layer
    std::set<std::string> m_Nodes, m_Open;           // dialogue nodes seen, and being walked
    StoryReach r;
};

}  // namespace

StoryReach StoryReach::Find(const std::string& root, const std::string& startMap, const Rules& rules, const std::string& presentTopic) {
    return Search(root, rules, presentTopic).Run(startMap);
}

bool StoryReach::Possible(const json& conditions, const Rules& rules) const {
    if (conditions.is_array())
        return std::all_of(conditions.begin(), conditions.end(), [&](const json& c) { return Possible(c, rules); });
    if (!conditions.is_object()) return true;
    for (const auto& [kind, arg] : conditions.items()) {
        if (kind == "all" && !Possible(arg, rules)) return false;
        if (kind == "any" && arg.is_array() &&
            std::none_of(arg.begin(), arg.end(), [&](const json& c) { return Possible(c, rules); }))
            return false;
        if (kind == "not_flag") continue;   // before it is set
        if (const KindInfo* info = rules.Info(kind); info && info->use == KindInfo::Use::READS)
            for (const auto& name : info->spec.NamesIn(arg, info->topic))
                if (!Got(info->topic, name)) return false;
    }
    return true;
}
