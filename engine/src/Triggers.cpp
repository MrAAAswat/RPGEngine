#include "Triggers.hpp"

#include <algorithm>

using json = nlohmann::json;

namespace {

// What is wrong with the value an event's field has to match; "" if it is of the described type
// (Rules::DescribeEvent). A field nobody described takes text, a whole number, true or false.
std::string WrongValue(const json& value, const EventInfo* event, const std::string& field) {
    using T = ArgSpec::Type;
    for (const ArgSpec& spec : event ? event->fields : std::vector<ArgSpec>{}) {
        if (spec.key != field) continue;
        if (spec.type == T::NAME) return value.is_string() ? "" : "must be text";
        if (spec.type == T::INTEGER) return value.is_number_integer() ? "" : "must be a whole number";
        if (spec.type == T::BOOL) return value.is_boolean() ? "" : "must be true or false";
        if (spec.type == T::ENUM) {
            std::string known;
            for (const auto& v : spec.values) {
                if (value == v) return "";
                known += (known.empty() ? "" : ", ") + v;
            }
            return "must be one of: " + known;
        }
    }
    return value.is_string() || value.is_number_integer() || value.is_boolean() ? "" : "must be text or a whole number";
}

bool AsksForEnding(const Effects& effects) {
    return std::any_of(effects.begin(), effects.end(), [](const Effect& e) {
        return e.kind == "ending" || AsksForEnding(e.then) || AsksForEnding(e.otherwise);
    });
}

}  // namespace

void Triggers::Define(const json& file, const Rules& rules, std::vector<std::string>& errors,
                      const std::string& fileName) {
    m_Triggers.clear();
    if (!file.is_object() || !file.contains("triggers") || !file["triggers"].is_array()) {
        errors.push_back(fileName + ": missing the top-level \"triggers\" array");
        return;
    }
    std::set<std::string> ids;
    const json& list = file["triggers"];
    for (size_t i = 0; i < list.size(); ++i) {
        const json& t = list[i];
        std::string where = fileName + ": triggers[" + std::to_string(i) + "]";
        if (!t.is_object()) {
            errors.push_back(where + ": expected an object");
            continue;
        }
        const size_t before = errors.size();
        Trigger trigger;
        trigger.at = i;
        if (!t.contains("id") || !t["id"].is_string() || t["id"].get<std::string>().empty()) {
            errors.push_back(where + ": needs an \"id\"");
        } else {
            trigger.id = t["id"].get<std::string>();
            where = fileName + ": trigger \"" + trigger.id + "\"";
            if (!ids.insert(trigger.id).second) errors.push_back(where + ": the id is used twice");
        }

        const std::vector<std::string>* fields = nullptr;
        if (!t.contains("on") || !t["on"].is_string()) {
            errors.push_back(where + ": needs \"on\": an event type");
        } else {
            trigger.on = t["on"].get<std::string>();
            fields = rules.EventFields(trigger.on);
            if (!fields) {
                std::string known;
                for (const auto& type : rules.EventTypes()) known += (known.empty() ? "" : ", ") + type;
                errors.push_back(where + ": unknown event \"" + trigger.on + "\" (" + known + ")");
            }
        }

        for (const auto& [key, value] : t.items()) {
            if (key == "id" || key == "on" || key == "if" || key == "then" || key == "once") continue;
            if (fields && std::find(fields->begin(), fields->end(), key) == fields->end()) {
                errors.push_back(where + ": " + trigger.on + " has no field \"" + key + "\"");
                continue;
            }
            if (const std::string wrong = WrongValue(value, rules.Event(trigger.on), key); !wrong.empty())
                errors.push_back(where + ": \"" + key + "\" " + wrong);
            else trigger.match[key] = value.is_string() ? value.get<std::string>() : value.dump();
        }

        if (t.contains("once")) {
            if (!t["once"].is_boolean()) errors.push_back(where + ": \"once\" must be true or false");
            else trigger.once = t["once"].get<bool>();
        }
        if (t.contains("if")) trigger.when = rules.ParseConditions(t["if"], where + ": if", errors);
        if (!t.contains("then")) errors.push_back(where + ": needs \"then\": the effects");
        else trigger.then = rules.ParseEffects(t["then"], where + ": then", errors);
        trigger.ends = AsksForEnding(trigger.then);

        if (errors.size() == before) m_Triggers.push_back(std::move(trigger));
    }
}

std::vector<size_t> Triggers::Kept(const json& file, const Rules& rules) {
    Triggers triggers;
    std::vector<std::string> errors;   // the content checks report them
    triggers.Define(file, rules, errors);
    std::vector<size_t> kept;
    for (const auto& t : triggers.m_Triggers) kept.push_back(t.at);
    return kept;
}

bool Triggers::Fire(const Trigger& t, const GameEvent& event, GameContext& game, const Rules& rules, EffectResult& out) {
    if (t.on != event.type) return false;
    if (event.loaded && t.ends) return false;   // or a save would end as it loads; it waits for the next time
    if (t.once && m_Fired.count(t.id)) return false;
    for (const auto& [field, value] : t.match) {
        const auto it = event.fields.find(field);
        if (it == event.fields.end() || it->second != value) return false;
    }
    if (!rules.Holds(t.when, game)) return false;
    if (t.once) m_Fired.insert(t.id);
    rules.Run(t.then, game, out);
    return true;
}

int Triggers::Handle(const GameEvent& event, GameContext& game, const Rules& rules, EffectResult& out) {
    int fired = 0;
    for (const auto& t : m_Triggers) fired += Fire(t, event, game, rules, out);
    return fired;
}

void Triggers::HandleNext(GameContext& game, const Rules& rules, EffectResult& out, const std::function<bool()>& opened) {
    const GameEvent event = game.NextEvent();   // a copy: effects add events
    for (size_t i = event.from; i < m_Triggers.size(); ++i) {
        if (!Fire(m_Triggers[i], event, game, rules, out) || !opened()) continue;
        game.NextEvent().from = i + 1;
        return;
    }
    game.DropEvent();
}

json Triggers::Save() const { return {{"fired", std::vector<std::string>(m_Fired.begin(), m_Fired.end())}}; }

void Triggers::Load(const json& data) {
    m_Fired.clear();
    for (const auto& id : data.at("fired")) m_Fired.insert(id.get<std::string>());
}
