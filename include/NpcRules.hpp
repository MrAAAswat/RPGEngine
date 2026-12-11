#pragma once
// The rule parts of an npcs.json entry:
//
//   "visibleIf": [conditions]      shown and talkable only while these hold
//   "dialogue":  [ { "if": [conditions], "lines": ["..."] }, ..., { "lines": ["..."] } ]
//                                  the first entry whose "if" holds (none = always)
//   "then":      [effects]         run when the dialogue closes
//
// (Before phase 4 these were action/actionData/itemCategory/shopItems,
// flagToShow/flagToHide/flagRequired and dialogue.default/flags; those fields
// are now errors.)
#include "Rules.hpp"
#include <nlohmann/json.hpp>
#include <string>
#include <vector>

struct NpcDialogueEntry {
    Conditions when;
    std::vector<std::string> lines;
};

struct NpcRules {
    Conditions visibleIf;
    std::vector<NpcDialogueEntry> dialogue;
    Effects then;
};

// Reads one npcs.json entry. Problems go to `errors`, prefixed with `where`
// (e.g. "npcs.json: NPC 101").
NpcRules ParseNpcRules(const nlohmann::json& npc, const Rules& rules, const std::string& where,
                       std::vector<std::string>& errors);

// Every problem in an npcs.json document ({"npcs": [...]}).
std::vector<std::string> CheckNpcs(const nlohmann::json& npcsFile, const Rules& rules,
                                   const std::string& fileName = "npcs.json");

// What the NPC says now: the first dialogue entry that holds (empty if none).
std::vector<std::string> ChooseLines(const NpcRules& npc, const Rules& rules, const GameContext& game);
