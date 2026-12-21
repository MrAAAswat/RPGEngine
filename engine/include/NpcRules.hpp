#pragma once
// The rule parts of an npcs.json entry:
//
//   "visibleIf": [conditions]      shown and talkable only while these hold
//   "dialogue":  [ { "if": [conditions], "lines": ["..."] }, ..., { "lines": ["..."] } ]
//                                  the first entry whose "if" holds (none = always)
//   "dialogue":  "porter"         or a dialogue tree of dialogues.json
//   "looks":     [ { "if": [conditions], "texture": "Boy_Wet" }, ... ]
//                                  drawn as the first that holds, else as "texture"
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

struct NpcLook {
    Conditions when;
    std::string texture;
};

struct NpcRules {
    Conditions visibleIf;
    std::vector<NpcLook> looks;
    std::vector<NpcDialogueEntry> dialogue;
    std::string tree;   // instead of `dialogue`
    Effects then;
};

// Reads one npcs.json entry. Problems go to `errors`, prefixed with `where`
// (e.g. "npcs.json: NPC 101").
NpcRules ParseNpcRules(const nlohmann::json& npc, const Rules& rules, const std::string& where,
                       std::vector<std::string>& errors);

// Every problem in an npcs.json document ({"npcs": [...]}).
std::vector<std::string> CheckNpcs(const nlohmann::json& npcsFile, const Rules& rules,
                                   const std::string& fileName = "npcs.json");

// What the NPC says now: its dialogue tree, or the lines of the first entry
// that holds (none if none does).
struct NpcSpeech {
    std::string dialogue;
    std::vector<std::string> lines;
};
NpcSpeech ChooseSpeech(const NpcRules& npc, const Rules& rules, const GameContext& game);

// The texture of the first look that holds; "" = its own.
std::string LookNow(const NpcRules& npc, const Rules& rules, const GameContext& game);
