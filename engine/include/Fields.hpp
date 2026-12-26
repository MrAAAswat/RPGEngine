#pragma once
// The fields of one entry of a data file, read whatever they hold: a value of the wrong type gives
// the default, and is named in the same words everywhere.
//
//   const Fields npc(entry, "npcs.json: NPC 101", errors);
//   npc.Whole("sightRange", 0);   // "npcs.json: NPC 101: sightRange: must be a whole number"
//
// Fields(entry), without a list for the problems, reads the same and says nothing: for what goes
// through a file that a loader has judged already. The entry isn't copied: it has to be a variable
// that stays, not a temporary. Json: nlohmann::json, or the ordered_json the editors keep.
#include <nlohmann/json.hpp>

#include <cmath>
#include <limits>
#include <optional>
#include <string>
#include <utility>
#include <vector>

template <class Json> class Fields {
public:
    explicit Fields(const Json& entry) : Fields(entry, "", nullptr) {}
    Fields(const Json& entry, const std::string& where, std::vector<std::string>& errors)
        : Fields(entry, where + ": ", &errors) {}

    bool Has(const char* key) const { return Find(key) != nullptr; }
    float Number(const char* key, float fallback) const {
        const Json* value = Find(key);
        if (!value) return fallback;
        if (value->is_number()) return value->template get<float>();
        Error(key, "must be a number");
        return fallback;
    }
    bool Bool(const char* key, bool fallback) const {
        const Json* value = Find(key);
        if (!value) return fallback;
        if (value->is_boolean()) return value->template get<bool>();
        Error(key, "must be true or false");
        return fallback;
    }
    std::string Text(const char* key, const std::string& fallback) const {
        const Json* value = Find(key);
        if (!value) return fallback;
        if (value->is_string()) return value->template get<std::string>();
        Error(key, "must be text");
        return fallback;
    }
    int Whole(const char* key, int fallback) const { return Whole(key).value_or(fallback); }
    // 3.0 is a whole number too, as it is for the schemas.
    std::optional<int> Whole(const char* key) const {
        const Json* value = Find(key);
        if (!value) return std::nullopt;
        const double number = value->is_number() ? value->template get<double>() : 0.5;
        if (number != std::floor(number)) {
            Error(key, "must be a whole number");
            return std::nullopt;
        }
        if (number < std::numeric_limits<int>::min() || number > std::numeric_limits<int>::max()) {
            Error(key, value->dump() + " is too big");
            return std::nullopt;
        }
        return static_cast<int>(number);
    }
    // The entry's "id" as tiles, props, NPCs and items have it, if it can be used: written as a
    // whole number (101, not 101.0), since that is how it is looked for in the file.
    std::optional<int> Id() const {
        if (const Json* value = Find("id"); value && value->is_number_integer()) return Whole("id");
        Error("id", "must be a whole number");
        return std::nullopt;
    }

    // The object at `key`, for its own fields ("movement.type"); an empty one if there is none.
    Fields Object(const char* key) const {
        static const Json none = Json::object();
        const Json* value = Find(key);
        if (value && !value->is_object()) Error(key, "must be an object");
        return {value && value->is_object() ? *value : none, m_Where + key + ".", m_Errors};
    }
    // The objects in the list at `key`, for their fields ("patrolPoints[0].x").
    std::vector<Fields> Objects(const char* key) const {
        std::vector<Fields> objects;
        const Json* value = Find(key);
        if (value && !value->is_array()) Error(key, "must be a list");
        for (size_t i = 0; value && value->is_array() && i < value->size(); ++i) {
            const std::string at = key + ("[" + std::to_string(i) + "]");
            if ((*value)[i].is_object()) objects.push_back(Fields((*value)[i], m_Where + at + ".", m_Errors));
            else Error(at, "must be an object");
        }
        return objects;
    }

    void Error(const std::string& key, const std::string& problem) const {
        if (m_Errors) m_Errors->push_back(m_Where + key + ": " + problem);
    }

private:
    Fields(const Json& entry, std::string where, std::vector<std::string>* errors)
        : m_Entry(&entry), m_Where(std::move(where)), m_Errors(errors) {}
    const Json* Find(const char* key) const {   // null if the entry has none, or isn't an object
        const auto it = m_Entry->find(key);
        return it == m_Entry->end() ? nullptr : &*it;
    }

    const Json* m_Entry;
    std::string m_Where;   // what every message starts with
    std::vector<std::string>* m_Errors;
};
