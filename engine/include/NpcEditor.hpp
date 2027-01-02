#pragma once
// People in npcs.json, for the map editor: a new person from a form, a new
// person like one that exists, a free id, and what an entry gets wrong. Pure:
// it makes JSON entries and says what is wrong; MapViewerModel writes them.
#include "MapCatalog.hpp"

#include <nlohmann/json.hpp>

#include <functional>
#include <string>
#include <utility>
#include <vector>

struct PersonForm {
    std::string name;                // required by the form; npcs.json can do without
    std::string texture;             // a sprite in Resources/npcs: <texture>_Down.png
    std::string facing = "Down";     // Down, Up, Left or Right
    bool wanders = false;            // else stands still
    std::vector<std::string> lines;  // what they say; none = nothing
};

namespace NpcEditor {
// NPC ids: 100-199 first, then 1000-1999. An id is free if no prop, NPC or item has it.
constexpr int FIRST_ID = 100, LAST_ID = 199, MORE_FIRST = 1000, MORE_LAST = 1999;
int FreeId(const MapCatalog& catalog);   // 0 if there is none

// The sprites a person can wear: the <name>_Down.png files of `folders`' npcs/, sorted, without repeats.
std::vector<std::string> Sprites(const std::vector<std::string>& resourceRoots);
// "" if the form can make a person; else what to fix.
std::string Problem(const PersonForm& form, const MapCatalog& catalog, const std::vector<std::string>& sprites);
// The npcs.json entry for the form, without an id (MapViewerModel::PlacePerson gives it one).
nlohmann::ordered_json NewEntry(const PersonForm& form);
// A new person like `entry`: everything but its id, and `name` instead of its name ("" = none).
nlohmann::ordered_json LikeThis(const nlohmann::ordered_json& entry, const std::string& name);
// The entry with `id` as its first field.
nlohmann::ordered_json WithId(const nlohmann::ordered_json& entry, int id);

// What is wrong with an npcs.json entry that the game doesn't refuse: fields it
// never reads, a flagOnInteract that can't happen, walk directions without a sprite.
// `exists(path)` says whether an image file is there (relative to Resources: "npcs/X_Up.png").
std::vector<std::string> Warnings(const nlohmann::json& entry, const std::function<bool(const std::string&)>& exists);

// Why the person window can't swap this "dialogue" for a conversation: it has
// typed lines, which would be lost. "" if there are none.
std::string ConversationBlocked(const nlohmann::ordered_json& dialogue);
// Why "Let the player choose..." can't make a conversation of it: only what is always said can
// become its question. "" if it can.
std::string ChoiceBlocked(const nlohmann::ordered_json& dialogue);
// Whether its lines at `index` can never be said, because some above them always are.
bool NeverSaid(const nlohmann::ordered_json& dialogue, size_t index);

// The entry for people, a line per thing: ("says", "Hello."), ("appears when", "flag met_ta1"), ...
std::vector<std::pair<std::string, std::string>> Summary(const nlohmann::json& entry);

// "movement", as the game reads it (Map.cpp: defaults STILL, every 2.0 s, radius 3).
struct Movement {
    std::string type = "STILL";   // STILL, WANDER, PATROL, LOOK_AROUND
    int radius = 3;               // WANDER: cells from where they stand
    float interval = 2.0f;        // seconds between steps or turns
    std::vector<std::pair<int, int>> points;   // PATROL: cells to walk between
};
const std::vector<std::string>& MovementTypes();
Movement MovementOf(const nlohmann::ordered_json& movement);
// `movement` changed as `m` says; what is unchanged keeps its bytes' worth (0 stays 0, not 0.0), other keys stay.
nlohmann::ordered_json FromMovement(const Movement& m, const nlohmann::ordered_json& movement);

}  // namespace NpcEditor
