#include "StoryReach.hpp"

#include "ContentTools.hpp"
#include "Fields.hpp"
#include "GameConfig.hpp"
#include "GeneratedMaps.hpp"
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
        ReadAfter();
        m_Warps = ContentTools::ReadWarps(root, nullptr);
    }

    StoryReach Run(const std::string& start) {
        r.maps.insert(start);
        for (size_t before = 0; before != Size();) {
            before = Size();
            m_Nodes.clear();
            for (const auto& w : m_Warps)
                if (r.maps.count(w.from)) r.maps.insert(w.to);
            for (const auto& map : std::set<std::string>(r.maps)) Visit(map);
            for (const auto& t : m_Triggers)
                if (Fires(t) && Holds(t, "if")) Apply(t.value("then", json()));
            for (const auto& s : m_Situations) {   // story.json: once its "after" are reached and its "when" can hold
                if (!s.is_object() || !s.contains("id") || !s["id"].is_string() || !Holds(s, "when")) continue;
                const std::string id = s["id"].get<std::string>();
                const auto& before = m_After[id];
                if (std::all_of(before.begin(), before.end(), [&](const std::string& b) { return r.Got("situation", b); }))
                    r.got.insert({"situation", id});
            }
        }
        return r;
    }

private:
    size_t Size() const { return r.maps.size() + r.dialogues.size() + r.npcs.size() + r.got.size() + m_Obtained.size() + m_ComesBack.size(); }
    bool Holds(const json& j, const char* key) const { return !j.contains(key) || r.Possible(j[key], m_Rules); }

    // The situations each waits for, less those Story::Define leaves out (and reports):
    // one that isn't there, itself, and one that closes a circle.
    void ReadAfter() {
        std::vector<StorySituation> situations;
        std::set<std::string> ids;
        for (const auto& s : m_Situations)
            if (s.is_object() && s.contains("id") && s["id"].is_string() && ids.insert(s["id"].get<std::string>()).second) {
                situations.emplace_back();
                situations.back().id = s["id"].get<std::string>();
                situations.back().after = ArgSpec::Names("situation").NamesIn(s.value("after", json()), "situation");
            }
        for (auto& s : situations)
            s.after.erase(std::remove_if(s.after.begin(), s.after.end(), [&](const std::string& b) { return b == s.id || !ids.count(b); }),
                          s.after.end());
        DropCircles(situations);
        for (auto& s : situations) m_After[s.id] = std::move(s.after);
    }

    void Visit(const std::string& map) {
        const auto it = m_Placed.find(map);
        if (it == m_Placed.end()) {
            std::set<int>& ids = m_Placed[map];
            if (GeneratedMaps::IsGenerated(map)) ids.insert(GameConfig::NPC_TA1);   // no files: MapGenerator puts its guards there
            else
                for (const auto& row : MapGrid::LoadCsv(m_Root + "/maps/" + map + "_props.csv")) ids.insert(row.begin(), row.end());
        }
        const std::set<int>& ids = m_Placed[map];
        for (const auto& item : m_Items)
            if (const auto id = Fields(item).Id(); id && ids.count(*id)) {
                const std::string name = Fields(item).Text("name", "");
                r.got.insert({"item", name});
                m_Obtained.insert(name);
            }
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
        // Once a pass, whatever the number of ways to it: what a later step makes possible, the next pass finds.
        if (!m_Nodes.insert(id).second) return;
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
            if (kind == "shop") {   // what is bought is had, but buying emits no ItemObtained
                for (const auto& name : CanBeBought(ReadShopItems(arg))) r.got.insert({"item", name});
            } else if (kind != "say" && kind != "warp" && kind != "start_dialogue") {
                const KindInfo* info = m_Rules.Info(kind);
                const bool says = info && !info->topic.empty() && (info->use == KindInfo::Use::SETS || info->use == KindInfo::Use::CLEARS);
                const auto names = says ? info->spec.NamesIn(arg, info->topic) : std::vector<std::string>{};
                if (names.empty()) m_ComesBack.insert("");   // it doesn't say what it changes: maybe any item
                for (const auto& name : names) {
                    if (info->use == KindInfo::Use::SETS) r.got.insert({info->topic, name});
                    if (info->topic == "item" && kind != "take_item") (info->use == KindInfo::Use::SETS ? m_Obtained : m_ComesBack).insert(name);
                }
            }
            if (kind == "start_dialogue" && arg.is_string()) Talk(arg.get<std::string>());
            if (kind == "warp" && arg.is_string()) {
                std::istringstream in(arg.get<std::string>());
                if (std::string map; in >> map) r.maps.insert(map);
            }
        }
    }

    // Could the player get this item with the event ItemObtained?
    bool Obtained(const std::string& item) const {
        return m_Obtained.count(item) || (r.Got("item", item) && (m_ComesBack.count("") || m_ComesBack.count(item)));
    }
    bool ObtainsAny() const {
        return std::any_of(r.got.begin(), r.got.end(), [&](const auto& thing) { return thing.first == "item" && Obtained(thing.second); });
    }

    // Could the event it waits for happen? Fields it doesn't know are taken to match.
    bool Fires(const json& t) const {
        if (Text(t.value("on", json())) == "ItemObtained" && !(t.contains("item") ? Obtained(Text(t["item"])) : ObtainsAny())) return false;
        for (const auto& [field, value] : t.items()) {
            const std::string name = Text(value);
            if (field == "map" && !r.maps.count(name)) return false;
            if (field == "npc" && std::none_of(r.npcs.begin(), r.npcs.end(), [&](int id) { return std::to_string(id) == name; })) return false;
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
    std::map<std::string, std::vector<std::string>> m_After;   // situation -> those reached before it
    std::vector<ContentTools::Warp> m_Warps;
    std::map<std::string, std::set<int>> m_Placed;   // map -> ids on its props layer
    std::set<std::string> m_Nodes;                   // dialogue nodes seen in this pass
    std::set<std::string> m_Obtained;                // items got with the event ItemObtained: found or given, not bought
    std::set<std::string> m_ComesBack;               // items a game's own effect takes and may give back ("": any), bought ones too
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
