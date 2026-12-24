#pragma once
// The story as blocks joined by arrows, for the story view.
//
// With a story.json the blocks are its situations, in one lane per quest
// (main quests first), with an arrow from each situation of an `after` to the
// one that waits for it.
//
// Without one (FromStory finds no situations) the view is derived from the
// data: a block for each thing something sets or reads (a flag, an item, a
// clue: any KindInfo topic) and for each conversation (dialogue tree) something
// starts, in one lane per topic; an arrow from A to B when one place (an NPC, a
// trigger, a conversation, a map) reads A and sets B, and from a conversation to
// what it sets. "Reads the axe and sets helped" is "the axe leads to helped".
#include "Story.hpp"
#include "StoryIndex.hpp"

#include <string>
#include <vector>

struct StoryGraph {
    struct Node {
        std::string id;      // "situation:solved", "flag:met_ta1", "dialogue:cook": topic:name
        std::string topic;   // "situation", "flag", "item", "dialogue", ...
        std::string name;    // the situation's or the thing's own id
        std::string title;   // what the block says: the situation's title, or its name
        std::string lane;    // the quest (situations) or the topic (derived)
        bool ends = false;   // a situation that ends its quest
        bool live = true;    // derived: something that happens in the game sets or reads it
        int sets = 0, reads = 0;   // derived: how many places set (or start) and read it
    };
    struct Edge {
        std::string from, to;   // node ids
        bool operator==(const Edge& o) const { return from == o.from && to == o.to; }
    };
    struct Lane {
        std::string id, title;
        bool main = false;
    };

    std::vector<Node> nodes;   // situations in file order; derived: by lane, then name
    std::vector<Edge> edges;   // no duplicates, no edge from a node to itself
    std::vector<Lane> lanes;   // top to bottom; only lanes that hold a node
    bool derived = false;

    // The situations of `story`; if it has none, Derive(index).
    static StoryGraph FromStory(const Story& story, const StoryIndex& index);
    static StoryGraph Derive(const StoryIndex& index);

    const Node* Find(const std::string& id) const;
    std::vector<std::string> Before(const std::string& id) const;   // the nodes with an arrow to it, in edge order
    std::vector<std::string> After(const std::string& id) const;    // the nodes it has an arrow to
    // A node id from "topic:name" parts.
    static std::string Id(const std::string& topic, const std::string& name) { return topic + ":" + name; }
};
