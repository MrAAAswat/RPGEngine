#include "Story.hpp"

#include <algorithm>
#include <functional>

using json = nlohmann::json;

namespace {

std::string Joined(const std::vector<std::string>& names) {
    std::string s;
    for (const auto& n : names) s += (s.empty() ? "" : ", ") + n;
    return s;
}

bool IsName(const json& j) { return j.is_string() && !j.get<std::string>().empty(); }

// The fields an entry may have; any other is a mistake (a typo would otherwise do nothing).
void Unexpected(const json& entry, const std::vector<std::string>& known, const std::string& where,
                std::vector<std::string>& errors) {
    for (const auto& [key, value] : entry.items())
        if (std::find(known.begin(), known.end(), key) == known.end())
            errors.push_back(where + ": unexpected \"" + key + "\" (" + Joined(known) + ")");
}

void Text(const json& entry, const char* key, std::string& into, const std::string& where, std::vector<std::string>& errors) {
    if (!entry.contains(key)) return;
    if (entry[key].is_string()) into = entry[key].get<std::string>();
    else errors.push_back(where + ": " + key + ": expected text");
}

void Bool(const json& entry, const char* key, bool& into, const std::string& where, std::vector<std::string>& errors) {
    if (!entry.contains(key)) return;
    if (entry[key].is_boolean()) into = entry[key].get<bool>();
    else errors.push_back(where + ": " + key + ": expected true or false");
}

}  // namespace

void Story::ReadIds(const json& file) {
    m_Ids.clear();
    if (!file.is_object() || !file.contains("situations") || !file["situations"].is_array()) return;
    for (const auto& s : file["situations"])
        if (s.is_object() && s.contains("id") && IsName(s["id"])) {
            const std::string id = s["id"].get<std::string>();
            if (!Knows(id)) m_Ids.push_back(id);
        }
}

bool Story::Knows(const std::string& situation) const {
    return std::find(m_Ids.begin(), m_Ids.end(), situation) != m_Ids.end();
}

const StorySituation* Story::Find(const std::string& id) const {
    for (const auto& s : m_Situations)
        if (s.id == id) return &s;
    return nullptr;
}

const StoryQuest* Story::FindQuest(const std::string& id) const {
    for (const auto& q : m_Quests)
        if (q.id == id) return &q;
    return nullptr;
}

std::vector<std::pair<std::string, std::string>> DropCircles(std::vector<StorySituation>& situations) {
    std::vector<std::pair<std::string, std::string>> dropped;
    std::map<std::string, int> seen;   // 1: on the path being followed, 2: done
    std::vector<std::string> path;
    std::function<void(StorySituation&)> follow = [&](StorySituation& s) {
        seen[s.id] = 1;
        path.push_back(s.id);
        for (size_t k = 0; k < s.after.size();) {
            const std::string before = s.after[k];
            if (seen[before] == 1) {
                std::string circle;
                for (auto it = std::find(path.begin(), path.end(), before); it != path.end(); ++it) circle += *it + " after ";
                dropped.emplace_back(s.id, circle + before);
                s.after.erase(s.after.begin() + static_cast<std::ptrdiff_t>(k));
                continue;
            }
            if (seen[before] == 0)
                for (auto& other : situations)
                    if (other.id == before) follow(other);
            ++k;
        }
        path.pop_back();
        seen[s.id] = 2;
    };
    for (auto& s : situations)
        if (seen[s.id] == 0) follow(s);
    return dropped;
}

void Story::Define(const json& file, const Rules& rules, std::vector<std::string>& errors, const std::string& fileName) {
    m_Quests.clear();
    m_Situations.clear();
    m_Flags.clear();
    m_StrictFlags = false;
    m_Reached.clear();
    if (file.is_null()) return;
    if (!file.is_object()) {
        errors.push_back(fileName + ": expected an object with \"situations\"");
        return;
    }
    Unexpected(file, {"$schema", "quests", "situations", "flags", "strictFlags"}, fileName, errors);

    if (file.contains("quests")) {
        const json& quests = file["quests"];
        if (!quests.is_array()) errors.push_back(fileName + ": quests: expected a list");
        for (size_t i = 0; quests.is_array() && i < quests.size(); ++i) {
            const json& q = quests[i];
            std::string where = fileName + ": quests[" + std::to_string(i) + "]";
            if (!q.is_object()) {
                errors.push_back(where + ": expected an object");
                continue;
            }
            if (!q.contains("id") || !IsName(q["id"])) {
                errors.push_back(where + ": needs an \"id\"");
                continue;
            }
            StoryQuest quest;
            quest.id = q["id"].get<std::string>();
            where = fileName + ": quest \"" + quest.id + "\"";
            if (FindQuest(quest.id)) {
                errors.push_back(where + ": the id is used twice");
                continue;
            }
            Text(q, "title", quest.title, where, errors);
            Bool(q, "main", quest.main, where, errors);
            Unexpected(q, {"id", "title", "main"}, where, errors);
            m_Quests.push_back(std::move(quest));
        }
    }

    std::vector<std::string> questIds;
    for (const auto& q : m_Quests) questIds.push_back(q.id);
    if (!file.contains("situations") || !file["situations"].is_array()) {
        errors.push_back(fileName + ": missing the top-level \"situations\" list");
    } else {
        const json& list = file["situations"];
        std::set<std::string> named;   // every id, for `after`, which may name a later one
        for (const auto& s : list)
            if (s.is_object() && s.contains("id") && IsName(s["id"])) named.insert(s["id"].get<std::string>());
        for (size_t i = 0; i < list.size(); ++i) {
            const json& s = list[i];
            std::string where = fileName + ": situations[" + std::to_string(i) + "]";
            if (!s.is_object()) {
                errors.push_back(where + ": expected an object");
                continue;
            }
            if (!s.contains("id") || !IsName(s["id"])) {
                errors.push_back(where + ": needs an \"id\"");
                continue;
            }
            StorySituation situation;
            situation.id = s["id"].get<std::string>();
            where = fileName + ": situation \"" + situation.id + "\"";
            if (Find(situation.id)) {
                errors.push_back(where + ": the id is used twice");
                continue;
            }
            if (s.contains("quest")) {
                if (!IsName(s["quest"])) errors.push_back(where + ": quest: expected the id of a quest");
                else if (const std::string quest = s["quest"].get<std::string>(); !FindQuest(quest))
                    errors.push_back(where + ": quest: no quest \"" + quest + "\" in quests" +
                                     (questIds.empty() ? "" : " (" + Joined(questIds) + ")"));
                else situation.quest = quest;
            }
            Text(s, "title", situation.title, where, errors);
            Text(s, "about", situation.about, where, errors);
            if (s.contains("after")) {
                const json& after = s["after"];
                std::vector<json> names;
                if (after.is_array()) names.assign(after.begin(), after.end());
                else names.push_back(after);
                for (const auto& a : names) {
                    if (!IsName(a)) {
                        errors.push_back(where + ": after: expected a situation's id or a list of them");
                        continue;
                    }
                    const std::string before = a.get<std::string>();
                    if (before == situation.id) errors.push_back(where + ": after: itself");
                    else if (!named.count(before)) errors.push_back(where + ": after: no situation \"" + before + "\"");
                    else if (std::count(situation.after.begin(), situation.after.end(), before))
                        errors.push_back(where + ": after: \"" + before + "\" twice");
                    else situation.after.push_back(before);
                }
            }
            if (s.contains("when")) {
                situation.when = rules.ParseConditions(s["when"], where + ": when", errors);
                situation.whenWritten = s["when"];
            }
            Bool(s, "ends", situation.ends, where, errors);
            Unexpected(s, {"id", "quest", "title", "about", "after", "when", "ends"}, where, errors);
            m_Situations.push_back(std::move(situation));
        }
    }

    for (const auto& [id, circle] : DropCircles(m_Situations))
        errors.push_back(fileName + ": situation \"" + id + "\": after: a circle, " + circle + ": none of them could ever be reached");

    if (file.contains("flags") && !file["flags"].is_object())
        errors.push_back(fileName + ": flags: expected an object: a flag's name -> {\"about\", \"situation\"}");
    if (file.contains("flags") && file["flags"].is_object())
        for (const auto& [name, f] : file["flags"].items()) {
            const std::string where = fileName + ": flags: \"" + name + "\"";
            if (name.empty()) {
                errors.push_back(fileName + ": flags: a flag needs a name");
                continue;
            }
            if (!f.is_object()) {
                errors.push_back(where + ": expected an object with \"about\" and/or \"situation\"");
                continue;
            }
            StoryFlag flag;
            Text(f, "about", flag.about, where, errors);
            if (f.contains("situation")) {
                if (!IsName(f["situation"])) errors.push_back(where + ": situation: expected a situation's id");
                else if (const std::string id = f["situation"].get<std::string>(); !Find(id))
                    errors.push_back(where + ": situation: no situation \"" + id + "\"");
                else flag.situation = id;
            }
            if (f.contains("was")) {
                if (!f["was"].is_array()) errors.push_back(where + ": was: expected a list of the names it had before");
                for (size_t i = 0; f["was"].is_array() && i < f["was"].size(); ++i) {
                    const std::string at = where + ": was[" + std::to_string(i) + "]";
                    if (!IsName(f["was"][i])) {
                        errors.push_back(at + ": expected a flag's old name");
                        continue;
                    }
                    const std::string old = f["was"][i].get<std::string>();
                    if (old == name || file["flags"].contains(old)) {
                        errors.push_back(at + ": \"" + old + "\" is a flag of its own");
                        continue;
                    }
                    if (const auto it = m_Renamed.find(old); it != m_Renamed.end()) {
                        errors.push_back(at + ": \"" + old + "\" was already renamed to \"" + it->second + "\"");
                        continue;
                    }
                    m_Renamed[old] = name;
                    flag.was.push_back(old);
                }
            }
            Unexpected(f, {"about", "situation", "was"}, where, errors);
            m_Flags[name] = std::move(flag);
        }
    Bool(file, "strictFlags", m_StrictFlags, fileName, errors);
}

bool Story::Ready(const StorySituation& s, const GameContext& game, const Rules& rules) const {
    if (Reached(s.id)) return false;
    for (const auto& before : s.after)
        if (!Reached(before)) return false;
    return rules.Holds(s.when, game);
}

std::vector<std::string> Story::Latch(const GameContext& game, const Rules& rules) {
    std::vector<std::string> now;
    for (bool changed = true; changed;) {   // one that comes after a later one in the file needs another round
        changed = false;
        for (const auto& s : m_Situations)
            if (Ready(s, game, rules)) {
                m_Reached.insert(s.id);
                now.push_back(s.id);
                changed = true;
            }
    }
    return now;
}

std::vector<std::string> Story::Update(GameContext& game, const Rules& rules) {
    const auto now = Latch(game, rules);
    for (const auto& id : now) game.Emit({"SituationReached", {{"situation", id}}});
    return now;
}

void Story::CatchUp(const GameContext& game, const Rules& rules) { Latch(game, rules); }

void Story::CarryOver(GameContext& game) const {
    for (const auto& [old, name] : m_Renamed) game.RenameFlag(old, name);
}

std::vector<std::string> Story::ReachedInOrder() const {
    std::vector<std::string> ids;
    for (const auto& s : m_Situations)
        if (Reached(s.id)) ids.push_back(s.id);
    return ids;
}

json Story::Save() const { return {{"reached", ReachedInOrder()}}; }

void Story::Load(const json& data) {
    m_Reached.clear();
    for (const auto& id : data.at("reached").get<std::vector<std::string>>())   // throws unless a list of names
        if (Find(id)) m_Reached.insert(id);                                       // a renamed one starts again
}

void RegisterStoryRules(Rules& rules, const Story& story) {
    rules.AddCondition(
        "situation", [&story](const GameContext&, const json& a) { return story.Reached(a.get<std::string>()); },
        [&story](const json& a) -> std::string {
            if (const std::string p = RuleArgs::CheckName(a); !p.empty()) return p;
            return story.Knows(a.get<std::string>()) ? "" : "no situation " + a.dump() + " in story.json";
        });
    rules.Describe("situation", {"true once the story has reached this situation (story.json)", "\"situation_id\"",
                                 "situation", KindInfo::Use::READS, ArgSpec::Name("situation")});
    rules.DescribeEvent("SituationReached", "a situation of story.json is reached",
                        {ArgSpec::Name("situation").Key("situation")});
    rules.AddNames("situation", [&story] { return story.Ids(); });
}
