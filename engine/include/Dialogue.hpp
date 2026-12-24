#pragma once
// Dialogue trees (Resources/data/dialogues.json): lines, effects and choices.
//
//   { "dialogues": [ { "id": "porter",
//       "start": [ { "if": [conditions], "node": "again" }, { "node": "hello" } ],   or "start": "hello"
//       "nodes": {
//         "hello": { "lines": ["Evening."], "then": [effects],
//                    "choices": [ { "text": "Where were you?", "if": [...], "then": [...], "goto": "alibi" },
//                                 { "text": "Good night." } ] },
//         "alibi": { "lines": ["Here."], "goto": "hello" } } } ] }
//
// A node says its lines, then runs "then". With choices, the ones whose "if"
// holds are offered beside its last line; picking one runs its "then" and goes
// to its "goto" (none = the dialogue ends). A node without choices, or with
// none to offer, goes to its own "goto". `say` lines are said in between.
//
//   "present": { "torn_letter": "node", "default": "node" }
// adds a choice that lets the player show one of the things they carry (what
// those are is up to the game: Presentables) and goes to that thing's node.
//
// No SDL: DialogueScreen draws what a DialogueRunner says is on screen.
#include "Rules.hpp"

#include <functional>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

struct DialogueChoice {
    std::string text;
    Conditions when;
    Effects then;
    std::string next;   // "" = the dialogue ends
};

struct DialogueNode {
    std::vector<std::string> lines;
    Effects then;
    std::vector<DialogueChoice> choices;
    std::map<std::string, std::string> present;   // thing (or "default") -> node
    std::string next;
};

struct DialogueStart {
    Conditions when;
    std::string node;
};

struct DialogueTree {
    std::string id;
    std::vector<DialogueStart> start;   // the first that holds; none: nothing to say
    std::map<std::string, DialogueNode> nodes;
};

// What the player can show in a dialogue ("present"). Set by the game.
struct Presentables {
    std::string prompt = "Show something.";   // the choice's text
    std::string back = "Never mind.";
    // The things the player has: id and name, in the order to list them.
    std::function<std::vector<std::pair<std::string, std::string>>(const GameContext&)> list;
    std::function<bool(const std::string& id)> exists;   // for checking the data
    std::string topic = "";   // what they are, as in KindInfo ("clue")
};

class DialogueLibrary {
public:
    void SetPresentables(Presentables p) { m_Presentables = std::move(p); }
    const Presentables& Presentable() const { return m_Presentables; }

    // Reads only the ids, so that `start_dialogue` can check its argument
    // while npcs.json, triggers.json and the dialogues themselves are parsed.
    void ReadIds(const nlohmann::json& file);
    // Replaces the trees; problems go to `errors` ("dialogues.json: dialogue
    // \"porter\": node \"hello\": ..."). Broken parts are left out.
    void Define(const nlohmann::json& file, const Rules& rules, std::vector<std::string>& errors,
                const std::string& fileName = "dialogues.json");
    bool Has(const std::string& id) const { return m_Ids.count(id) > 0; }
    std::vector<std::string> Ids() const { return {m_Ids.begin(), m_Ids.end()}; }
    const DialogueTree* Find(const std::string& id) const;

private:
    std::set<std::string> m_Ids;
    std::map<std::string, DialogueTree> m_Trees;
    Presentables m_Presentables;
};

// effect start_dialogue: ID (ActionScreen::StartDialogue).
void RegisterDialogueRules(Rules& rules, const DialogueLibrary& library, ActionScreen& screen);

// Walks one dialogue: plain lines or a tree. Line() and Options() are what is
// on the screen; Advance() is "next" and Choose() picks an option.
class DialogueRunner {
public:
    DialogueRunner(const Rules& rules, GameContext& game, const DialogueLibrary& library)
        : m_Rules(rules), m_Game(game), m_Library(library) {}

    // `before` is said first. False if there is nothing to say (then it isn't active).
    bool Start(const std::vector<std::string>& lines);
    bool Start(const DialogueTree& tree, const std::vector<std::string>& before = {});
    void Stop();

    bool Active() const { return m_Active; }
    const std::string& TreeId() const { return m_TreeId; }   // "" for plain lines
    std::string Line() const;
    const std::vector<std::string>& Options() const { return m_Options; }
    // The options are things to show, not choices.
    bool Presenting() const { return m_Presenting; }
    // The node takes things shown: whether it offers to depends on what there is to show.
    bool TakesThings() const { return m_Node && !m_Node->present.empty(); }
    // While presenting: the node that showing option `i` leads to ("" for the way back).
    std::string ShowLeadsTo(size_t option) const;
    // Where it stands, for a tool that walks every way through (StorySearch):
    // "tree/node#line", "+then" once the node's effects ran, "+showing" while presenting.
    std::string Where() const;

    void Advance();               // ignored while there are options
    void Choose(size_t option);   // ignored if there is no such option

private:
    void Enter(const std::string& node, std::vector<std::string> before);
    void Settle();       // runs what follows the last line, up to the next thing to read or choose
    void RunThen();
    void OfferChoices();
    void Follow(const std::string& next, std::vector<std::string> before = {});
    bool OnLastLine() const { return m_Index + 1 >= m_Lines.size(); }

    const Rules& m_Rules;
    GameContext& m_Game;
    const DialogueLibrary& m_Library;

    bool m_Active = false;
    std::string m_TreeId;
    const DialogueTree* m_Tree = nullptr;
    const DialogueNode* m_Node = nullptr;
    std::string m_NodeName;
    std::vector<std::string> m_Lines;
    size_t m_Index = 0;
    bool m_RanThen = false;
    int m_Hops = 0;      // nodes entered since something was on screen
    std::vector<std::string> m_Options;
    std::vector<const DialogueChoice*> m_Choices;   // one per option; nullptr = show something
    std::vector<std::string> m_Things;              // ids, while presenting
    bool m_Presenting = false;
};
