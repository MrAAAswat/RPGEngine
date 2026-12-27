#include "LostProperty.hpp"

#include "ItemDatabase.hpp"

#include <algorithm>

using json = nlohmann::json;

namespace {

// The text at `key`; "" and a message if there is none.
std::string Text(const json& j, const char* key, const std::string& where, std::vector<std::string>& errors) {
    if (j.is_object() && j.contains(key) && j[key].is_string() && !j[key].get<std::string>().empty()) return j[key].get<std::string>();
    errors.push_back(where + ": needs \"" + key + "\"");
    return "";
}

const json& List(const json& file, const char* key, std::vector<std::string>& errors) {
    static const json none = json::array();
    if (file.is_object() && file.contains(key) && file[key].is_array()) return file[key];
    errors.push_back(std::string("lost.json: missing the top-level \"") + key + "\" array");
    return none;
}

}  // namespace

void LostProperty::Define(const json& file, std::vector<std::string>& errors) {
    m_Things.clear();
    m_People.clear();
    for (const auto& t : List(file, "things", errors)) {
        LostThing thing;
        thing.item = Text(t, "item", "lost.json: things[" + std::to_string(m_Things.size()) + "]", errors);
        const std::string where = "lost.json: thing \"" + thing.item + "\"";
        if (!thing.item.empty() && !ItemDatabase::Has(thing.item)) errors.push_back(where + ": not in items.json");
        thing.look = Text(t, "look", where, errors);
        thing.about = Text(t, "about", where, errors);
        const size_t before = errors.size();
        if (t.is_object() && t.contains("kept") && t["kept"].is_array())
            for (const auto& line : t["kept"]) {
                if (line.is_string()) thing.kept.push_back(line.get<std::string>());
                else errors.push_back(where + ": \"kept\": every line must be text");
            }
        if (thing.kept.empty() && errors.size() == before) errors.push_back(where + ": \"kept\" needs at least one line");
        m_Things.push_back(std::move(thing));
    }
    for (const auto& p : List(file, "people", errors)) {
        WaitingPerson person;
        person.id = Text(p, "id", "lost.json: people[" + std::to_string(m_People.size()) + "]", errors);
        const std::string where = "lost.json: person \"" + person.id + "\"";
        person.name = Text(p, "name", where, errors);
        person.texture = Text(p, "texture", where, errors);
        const json leaves = p.is_object() ? p.value("leaves", json::object()) : json::object();
        for (const auto& thing : m_Things) person.leaves[thing.item] = Text(leaves, thing.item.c_str(), where + ": leaves", errors);
        for (const auto& [item, line] : leaves.items())
            if (!Thing(item)) errors.push_back(where + ": leaves: \"" + item + "\" isn't one of the things");
        if (p.is_object() && p.contains("away")) {
            person.away = Text(p, "away", where, errors);
            if (!person.away.empty() && !Thing(person.away)) errors.push_back(where + ": away: \"" + person.away + "\" isn't one of the things");
        }
        m_People.push_back(std::move(person));
    }
    if (m_Things.size() != m_People.size() + 1)
        errors.push_back("lost.json: there must be one thing more than there are people (" + std::to_string(m_Things.size()) + " and " +
                         std::to_string(m_People.size()) + ")");
}

const LostThing* LostProperty::Thing(const std::string& item) const {
    const auto it = std::find_if(m_Things.begin(), m_Things.end(), [&](const LostThing& t) { return t.item == item; });
    return it == m_Things.end() ? nullptr : &*it;
}

const WaitingPerson* LostProperty::Person(const std::string& id) const {
    const auto it = std::find_if(m_People.begin(), m_People.end(), [&](const WaitingPerson& p) { return p.id == id; });
    return it == m_People.end() ? nullptr : &*it;
}

std::string LostProperty::HeldBy(const std::string& person) const {
    const auto it = m_Holders.find(person);
    return it == m_Holders.end() ? "" : it->second;
}

std::string LostProperty::HolderOf(const std::string& item) const {
    for (const auto& [person, held] : m_Holders)
        if (held == item) return person;
    return "";
}

const LostThing* LostProperty::Left() const {
    if (m_People.empty() || m_Holders.size() < m_People.size()) return nullptr;
    for (const auto& t : m_Things)
        if (HolderOf(t.item).empty()) return &t;
    return nullptr;
}

bool LostProperty::HandOver(GameContext& game, const std::string& item, const std::string& person) {
    if (!game.TakeItem(item)) return false;
    TakeBack(game, person);
    m_Holders[person] = item;
    game.Emit({"HandedOver", {{"item", item}, {"person", person}}});
    return true;
}

bool LostProperty::TakeBack(GameContext& game, const std::string& person) {
    const auto it = m_Holders.find(person);
    if (it == m_Holders.end()) return false;
    game.GiveItem(it->second, ItemDatabase::GetProperties(it->second).category);
    m_Holders.erase(it);
    return true;
}

void LostProperty::Load(const json& data) {
    std::map<std::string, std::string> holders;
    for (const auto& [person, item] : data.at("holders").items())
        if (Person(person) && Thing(item.get<std::string>())) holders[person] = item.get<std::string>();
    m_Holders = std::move(holders);
}

void RegisterLostPropertyRules(Rules& rules, LostProperty& lost) {
    using Use = KindInfo::Use;
    const auto person = [&lost](const json& a) -> std::string {
        if (!a.is_string()) return "expected the id of a person in lost.json, got " + a.dump();
        return lost.Person(a.get<std::string>()) ? "" : "no person " + a.dump() + " in lost.json";
    };
    const auto both = [&lost, person](const json& a) -> std::string {
        if (!a.is_object() || a.size() != 2 || !a.contains("item") || !a.contains("person") || !a["item"].is_string())
            return "expected {\"item\": \"Thing\", \"person\": \"id\"}, got " + a.dump();
        if (!lost.Thing(a["item"].get<std::string>())) return "no thing " + a["item"].dump() + " in lost.json";
        return person(a["person"]);
    };
    const auto text = [](const json& a, const char* key) { return a.at(key).get<std::string>(); };

    rules.AddCondition("holds", [&lost, text](const GameContext&, const json& a) { return lost.HeldBy(text(a, "person")) == text(a, "item"); }, both);
    const ArgSpec thingAndPerson = ArgSpec::Object({ArgSpec::Name("thing").Key("item"), ArgSpec::Name("person").Key("person")});
    rules.Describe("holds", {"true if this person was given this thing", "{\"item\": \"Thing\", \"person\": \"id\"}", "item", Use::READS,
                             thingAndPerson});
    rules.AddCondition("has_something", [&lost](const GameContext&, const json& a) { return !lost.HeldBy(a.get<std::string>()).empty(); }, person);
    rules.Describe("has_something", {"true if this person was given anything", "\"person_id\"", "", Use::NONE, ArgSpec::Name("person")});
    rules.AddCondition(
        "served", [&lost](const GameContext&, const json& a) { return lost.Served() >= a.get<int>(); },
        [&lost](const json& a) -> std::string {
            const int most = static_cast<int>(lost.People().size());
            return a.is_number_integer() && a.get<int>() >= 1 && a.get<int>() <= most ? "" : "expected a number from 1 to " + std::to_string(most);
        });
    rules.Describe("served", {"true if at least this many people hold something", "a number", "", Use::NONE, ArgSpec::Integer(1)});

    rules.AddEffect("hand_over", [&lost, text](GameContext& g, const json& a, EffectResult&) { lost.HandOver(g, text(a, "item"), text(a, "person")); }, both);
    rules.Describe("hand_over", {"gives a thing the player carries to a person; what they held comes back",
                                 "{\"item\": \"Thing\", \"person\": \"id\"}", "item", Use::CLEARS, thingAndPerson});
    rules.AddEffect("take_back", [&lost](GameContext& g, const json& a, EffectResult&) { lost.TakeBack(g, a.get<std::string>()); }, person);
    rules.Describe("take_back", {"the person gives back what they hold", "\"person_id\"", "", Use::NONE, ArgSpec::Name("person")});
    rules.DescribeEvent("HandedOver", "the player gives a person a thing",
                        {ArgSpec::Name("thing").Key("item"), ArgSpec::Name("person").Key("person")});
    rules.AddNames("person", [&lost] {
        std::vector<std::string> ids;
        for (const auto& p : lost.People()) ids.push_back(p.id);
        return ids;
    });
    rules.AddNames("thing", [&lost] {
        std::vector<std::string> items;
        for (const auto& t : lost.Things()) items.push_back(t.item);
        return items;
    });
}
