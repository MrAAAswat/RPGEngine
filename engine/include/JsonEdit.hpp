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

// Changes at a JSON pointer, for what isn't a list of entries with ids (such as
// story.json's "flags", an object keyed by name) and for a name inside any
// value. Each, like Apply, leaves every other byte alone and returns false,
// with `error` and `out` untouched, unless the result reads back as the old
// file with exactly that change.
//
// Sets `key` of the object at `object` to `value` (added after its last field, in their style).
bool SetMember(const std::string& text, const std::string& object, const std::string& key,
               const nlohmann::ordered_json& value, std::string& out, std::string& error);
bool RemoveMember(const std::string& text, const std::string& object, const std::string& key, std::string& out,
                  std::string& error);
// Renames the field `from` of the object at `object`, keeping its value and place.
bool RenameMember(const std::string& text, const std::string& object, const std::string& from, const std::string& to,
                  std::string& out, std::string& error);
// Every string inside the value at `pointer` (the value itself, or any in it;
// never a field's name) that is `from` becomes `to`. False if there is none.
bool ReplaceString(const std::string& text, const std::string& pointer, const std::string& from, const std::string& to,
                   std::string& out, std::string& error);

// The things of a list, whatever they are, by the list's pointer and their place in it
// (0 first). One put in is written as its neighbour is: beside it, or on lines of its own.
// Taken out again, every byte is as it was; the only one leaves [].
bool InsertItem(const std::string& text, const std::string& list, size_t index, const nlohmann::ordered_json& value,
                std::string& out, std::string& error);
bool RemoveItem(const std::string& text, const std::string& list, size_t index, std::string& out, std::string& error);
// Two of them change places; what stands between them stays.
bool SwapItems(const std::string& text, const std::string& list, size_t a, size_t b, std::string& out, std::string& error);

}  // namespace JsonEdit
