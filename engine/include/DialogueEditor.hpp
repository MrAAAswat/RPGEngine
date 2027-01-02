#pragma once
// Dialogue trees (dialogues.json) as boxes and arrows, and their edits: the
// dialogue canvas of the Story panel. Pure: no ImGui, nothing written here.
//
// DialogueGraph reads one tree as it is written (file order, without the
// game's rules, so a half-written tree is still drawn): a box per node, a start
// box with an arrow to each node a "start" entry names, and an arrow for each
// goto, each choice that goes somewhere and each thing "present" takes.
// Blocks() gives the boxes as a StoryGraph, for StoryLayout to place.
//
// DialogueEditor's functions take the file's text and say what it becomes (a
// Result); each change is made through JsonEdit at a JSON pointer, so every
// other byte stays as it was. A change that would leave an arrow pointing at
// no node is refused, with the reason; one that leaves a node nothing leads to
// is made, and says so (the game's check calls that an error until it is
// linked again or taken away). AsEdit turns a Result into a StoryEditor::Edit
// for the panel's EditJournal: one undo step.
#include "StoryEditor.hpp"
#include "StoryGraph.hpp"

#include <nlohmann/json.hpp>

#include <string>
#include <vector>

struct DialogueGraph {
    static constexpr const char* START = "(start)";   // the start box's block id (sorts before every node)

    struct Choice {
        std::string text, to;   // to: "" ends the dialogue
        bool when = false, then = false;   // it has conditions, effects
    };
    struct Node {
        std::string name;
        std::vector<std::string> lines;
        bool then = false;   // it runs effects
        std::vector<Choice> choices;
        std::vector<std::pair<std::string, std::string>> present;   // thing (or "default") -> node, as written
        std::string to;                                             // its goto
        bool reached = true;                                        // the start leads to it
        bool ends = false;   // the dialogue can end here (no goto and nothing to choose, or a choice that ends)
    };
    struct Arrow {
        enum class Kind { START, GOTO, CHOICE, PRESENT };
        Kind kind = Kind::GOTO;
        std::string from, to;   // node names; from is "" for START
        std::string label;      // a choice's text, a thing shown; "" otherwise
        bool when = false;      // a start entry's or a choice's conditions
        size_t index = 0;       // the start entry's or the choice's place in its list
    };

    std::string id;
    bool found = false;               // the file has this tree
    nlohmann::ordered_json written;   // the tree's entry as written (null if not found)
    std::vector<Node> nodes;          // in file order
    std::vector<Arrow> arrows;        // start entries, then each node's goto, choices and present
    bool startConditions = false;     // some start entry has conditions

    static DialogueGraph Of(const std::string& text, const std::string& tree);
    // The ids of the trees in a dialogues.json, in file order.
    static std::vector<std::string> Trees(const std::string& text);

    const Node* Find(const std::string& name) const;
    // Nodes the start doesn't lead to, in file order.
    std::vector<std::string> Unreached() const;
    // The arrows that lead to `name`, in words: "the start", "\"ask\": choice \"Who has a key...\"".
    std::vector<std::string> LeadingTo(const std::string& name) const;

    // The boxes for StoryLayout: START and "node:<name>", in one lane; an
    // arrow for each pair joined (hub loops are left out by StoryLayout).
    StoryGraph Blocks() const;
    static std::string BlockId(const std::string& node) { return "node:" + node; }
    // The node a block id names ("" for START or anything else).
    static std::string NodeOf(const std::string& block);
};

namespace DialogueEditor {

struct Result {
    std::string text;      // the file's new text
    std::string what;      // for people and the undo history
    std::string warning;   // made, but: "nothing leads to \"look\" now..."
    std::string error;     // refused (text is "")
    bool Ok() const { return error.empty(); }
};

// The file at `path` (as it was read: `before`) changed by `result`, as one step.
StoryEditor::Edit AsEdit(const std::string& path, const std::string& before, const Result& result);

// A first conversation, from what somebody called `name` says: they ask it, the player answers
// "Yes." or "No.", and each answer has a node with a line of theirs. `id` is the tree's, made from
// the name. Its question is the node "ask".
Result NewChoice(const std::string& text, const std::string& name, const std::vector<std::string>& lines, std::string* id = nullptr);

// Nodes. A name is letters, digits and _.
// Renames a node and every arrow to it (the start, gotos, choices, present) in one step.
Result RenameNode(const std::string& text, const std::string& tree, const std::string& from, const std::string& to);
// A new node saying `lines`, reached from `from` ("" for nothing yet): as a new
// choice saying `choice`, or with choice "" after from's lines (from goes to
// it and it goes where from went).
Result AddNode(const std::string& text, const std::string& tree, const std::string& name,
               const std::vector<std::string>& lines, const std::string& from, const std::string& choice = "");
// Refused while anything leads to it.
Result RemoveNode(const std::string& text, const std::string& tree, const std::string& node);
// Its lines (none: the field goes).
Result SetLines(const std::string& text, const std::string& tree, const std::string& node,
                const std::vector<std::string>& lines);
// Its effects ("then"; an empty list takes the field away).
Result SetEffects(const std::string& text, const std::string& tree, const std::string& node,
                  const nlohmann::ordered_json& effects);
// Where it goes after its lines ("goto"; "" takes it away: the dialogue ends there).
Result Link(const std::string& text, const std::string& tree, const std::string& node, const std::string& to);

// Choices, by their place in the node's list.
Result AddChoice(const std::string& text, const std::string& tree, const std::string& node, const std::string& choice,
                 const std::string& to = "");
// "text", "goto" ("" ends the dialogue), "if" or "then" (empty lists take them away).
Result SetChoice(const std::string& text, const std::string& tree, const std::string& node, size_t index,
                 const std::string& field, const nlohmann::ordered_json& value);
Result RemoveChoice(const std::string& text, const std::string& tree, const std::string& node, size_t index);
Result MoveChoice(const std::string& text, const std::string& tree, const std::string& node, size_t index, int by);

// What showing `thing` leads to ("default": anything not listed). to "" takes
// it away; the first entry must be "default", and "default" goes last. With
// `things` (the names the game can show), any other thing is refused.
Result SetPresent(const std::string& text, const std::string& tree, const std::string& node, const std::string& thing,
                  const std::string& to, const std::vector<std::string>* things = nullptr);

// The start: entries by place ("start": "node" is one entry without conditions).
Result SetStart(const std::string& text, const std::string& tree, size_t index, const std::string& node);
Result SetStartIf(const std::string& text, const std::string& tree, size_t index, const nlohmann::ordered_json& conditions);
// A new entry before the last one (which says where to start when nothing else holds).
Result AddStart(const std::string& text, const std::string& tree, const std::string& node);
Result RemoveStart(const std::string& text, const std::string& tree, size_t index);

// A name for a new node, from `base`, that the tree doesn't use.
std::string FreeName(const std::string& text, const std::string& tree, const std::string& base = "node");

}  // namespace DialogueEditor
