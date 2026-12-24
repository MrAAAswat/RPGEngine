#pragma once
// Changing entries of a data file's list (npcs.json "npcs", zones.json "zones"...)
// by id, while every other byte of the file stays as it was: its line endings,
// its spacing, the order of its fields, "$schema". Only the changed entry or
// field is written anew, in the style of its neighbours (one line per entry, or
// a line per field).
#include <nlohmann/json.hpp>

#include <optional>
#include <string>
#include <vector>

namespace JsonEdit {

struct Change {
    enum class Kind { SET, INSERT, REMOVE };
    Kind kind = Kind::SET;
    std::string list;              // the top-level array: "npcs", "zones", "triggers"...
    nlohmann::json key;            // the entry's "id" (a number or a string), never its index
    std::string field;             // "" = the whole entry; else one of its top-level fields
    nlohmann::ordered_json value;  // SET and INSERT
    nlohmann::json after;          // INSERT: the id of the entry it goes after; null = at the end

    static Change Set(std::string list, nlohmann::json key, std::string field, nlohmann::ordered_json value);
    static Change Insert(std::string list, nlohmann::ordered_json entry, nlohmann::json after = nullptr);   // key: entry's id
    static Change Remove(std::string list, nlohmann::json key, std::string field = "");
};

// `text` with the changes made in order. False, with `error` and `out`
// untouched, unless the result reads back as the old file with exactly these
// changes. Setting a field to the value it has leaves the bytes alone; a whole
// entry is set field by field, so the fields that stay keep their text.
bool Apply(const std::string& text, const std::vector<Change>& changes, std::string& out, std::string& error);

struct Location {
    int line = 0, col = 0;   // 1-based
};
// Where an entry (its '{') or one of its fields (its name) starts.
std::optional<Location> Locate(const std::string& text, const std::string& list, const nlohmann::json& key,
                               const std::string& field = "");
// Where the value a JSON pointer names starts ("/situations/3/when/0"); for a
// field of an object, where its name starts. "" is the whole file. nullopt if
// `text` isn't valid JSON or has no such value.
std::optional<Location> LocatePointer(const std::string& text, const std::string& pointer);

}  // namespace JsonEdit
