#pragma once
// Where each thing of the story is set, read and cleared: every flag, item,
// screen, situation and other KindInfo topic, found in npcs.json, dialogues.json,
// triggers.json, story.json, the maps and whatever the game adds (GameDefinition::AddStoryUses).
// A situation is "set" by story.json itself and "read" by the `after` of others,
// the condition `situation` and SituationReached triggers.
// Each use carries a StoryRef, so a tool can say exactly where it is.
// The story report is drawn from it; editors take their lists of names from it.
#include "Rules.hpp"
#include "StoryRef.hpp"

#include <nlohmann/json.hpp>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

class GameDefinition;

class StoryIndex {
public:
    enum class Use { SETS, READS, CLEARS };
    struct Entry {
        Use use;
        StoryRef where;
        std::string label;   // for people: "NPC 101 (TA0) on Class12F then"
        bool live = true;    // false: on an NPC that stands on no map, so it never happens
    };
    // A dialogue tree started from somewhere: an NPC's "dialogue": "id", or start_dialogue.
    struct Start {
        std::string dialogue;
        StoryRef where;
        std::string label;
    };
    struct Trigger {
        std::string id, on;
        std::vector<std::pair<std::string, std::string>> fields;   // the event's fields it names, as text
        bool once = false;
        StoryRef where;
    };
    // A field the game never acts on.
    struct Idle {
        StoryRef where;
        std::string label, why;
    };
    using Key = std::pair<std::string, std::string>;   // topic, name

    // `presentTopic`: what "present" in a dialogue asks for (Presentables::topic), or "".
    StoryIndex(const Rules& rules, std::string presentTopic);

    // Reads the data files and maps under `root` (a Resources folder), then
    // lets `game` add its own files. `game` may be null.
    void Read(const std::string& root, const GameDefinition* game);

    void Add(const std::string& topic, const std::string& name, Use use, const StoryRef& where, const std::string& label,
             bool live = true);
    // Conditions, effects, or anything that holds them (an NPC, a dialogue tree).
    void Walk(const nlohmann::json& j, const StoryRef& at, const std::string& label, bool live = true);

    const std::map<Key, std::vector<Entry>>& Things() const { return m_Things; }
    std::vector<Entry> Of(const std::string& topic, const std::string& name) const;
    std::set<std::string> Names(const std::string& topic) const;   // every name used for a topic
    const std::vector<Start>& Starts() const { return m_Starts; }
    const std::vector<Trigger>& Triggers() const { return m_Triggers; }
    const std::vector<Idle>& DoesNothing() const { return m_Idle; }
    std::vector<std::string> Topics() const { return m_Rules.Topics(); }
    // Whether anything can react to a topic: a kind that reads it, "present"
    // in a dialogue, or an event field named after it.
    bool Readable(const std::string& topic) const;

private:
    void ReadNpcs(const nlohmann::json& file, const std::map<int, std::vector<std::string>>& placed);
    void ReadTriggers(const nlohmann::json& file);
    void ReadSituations(const nlohmann::json& file);   // story.json

    const Rules& m_Rules;
    std::string m_PresentTopic;
    std::map<Key, std::vector<Entry>> m_Things;
    std::vector<Start> m_Starts;
    std::vector<Trigger> m_Triggers;
    std::vector<Idle> m_Idle;
};
