#pragma once
// What a player could ever get to: maps, and the flags, items, clues and
// screens that some effect can still give them, found by following warps,
// NPCs, dialogues, triggers and zones until nothing new turns up.
//
// It is generous: the order of things, conditions with "not", and walls inside
// a map are ignored. So what it calls out of reach really is.
#include "Rules.hpp"

#include <nlohmann/json.hpp>
#include <set>
#include <string>
#include <utility>

struct StoryReach {
    std::set<std::string> maps, dialogues;
    std::set<int> npcs;
    std::set<std::pair<std::string, std::string>> got;   // topic ("flag", "clue", ... see KindInfo) and name

    // Reads the data files and maps under `root` (a Resources folder).
    static StoryReach Find(const std::string& root, const std::string& startMap, const Rules& rules);

    bool Got(const std::string& topic, const std::string& name) const { return got.count({topic, name}) > 0; }
    // Could these conditions (as written in JSON) hold at some point?
    bool Possible(const nlohmann::json& conditions, const Rules& rules) const;
};
