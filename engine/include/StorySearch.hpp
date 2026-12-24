#pragma once
// Plays a game's story in every order, on the game's own rules, to find what
// one order of play shuts away for good (a lockout): a clue, item, flag,
// situation or screen that some order gets, while another reaches a point
// from which nothing can give it any more. StoryReach says what can be got at
// all; this says what can be missed.
//
// The player's moves are StoryReach's, taken one at a time on a real
// GameContext: talking to a placed NPC who is there (their words, or their
// dialogue tree along every choice and with every thing they can be shown,
// then their "then"), being seen by an NPC with a sight flag, picking up an
// item lying on a map, and walking into a map or a zone, or examining a prop,
// that a trigger waits for. After each, events are handled as App handles
// them (Story::Update, Triggers::Handle, a dialogue an effect starts), so
// every rule runs its own code. Walls inside a map are ignored (a map a warp
// joins is reachable), a screen is opened but not played (an accusation ends
// the game: it is no move), and nothing is bought in shops.
//
// Two states are one when the rules can't tell them apart: the flags set, the
// items, money, every module's StateKey, the maps reached, the items picked
// up, and what was once got and has gone again. At most `cap` states are
// visited; a search that stops there says so, and reports only the lockouts
// it is sure of.
//
// Most steps can't change what the order of play decides, and the search
// takes those at once ("Order" in StorySearch.cpp says which things the order
// can matter for, from the rules' KindInfo: what each kind reads, sets and
// clears, and that a kind whose name starts with "not" reads under a not).
// Only the steps that change such a thing are tried in every order, and a
// lockout's moves are those, with the steps taken at once that they needed.
// When the rules can't say (an effect whose KindInfo names no thing it
// changes, as Lost Property's take_back), every order is tried, up to
// PLAIN_CAP states, and the result says why.
#include "Dialogue.hpp"
#include "GameContext.hpp"
#include "Rules.hpp"
#include "StoryIndex.hpp"

#include <set>
#include <string>
#include <vector>

// The screen the search's rules report to (the rules are registered with it):
// what the effects of the last thing done asked for.
class SearchScreen : public ActionScreen {
public:
    void OpenShop(const std::vector<ShopItem>&) override { shop = true; }
    void Warp(const std::string& map, int, int) override { warps.push_back(map); }
    void StartDialogue(const std::string& id) override { dialogue = id; }
    void OpenScreen(const std::string& name) override { screens.push_back(name); }
    void Clear() {
        warps.clear();
        screens.clear();
        dialogue.clear();
        shop = false;
    }

    std::vector<std::string> warps, screens;
    std::string dialogue;
    bool shop = false;
};

struct StorySearch {
    static constexpr int CAP = 20000;
    static constexpr int PLAIN_CAP = 1000;   // when every order is tried
    using Key = StoryIndex::Key;   // topic and name: ("clue", "red_ink")

    struct Setup {
        std::string root;                    // a Resources folder: its maps and data files
        std::string start;                   // the map a new game starts on
        const Rules& rules;                  // registered with `screen`
        const DialogueLibrary& dialogues;
        GameContext& game;                   // with the game's modules; left as it was found
        SearchScreen& screen;
        const StoryIndex& index;             // where things are set: what to look out for
        std::set<std::string> menuScreens;   // screens the start menu opens at any time: never missed
        int cap = CAP;
        bool reduce = true;                  // take at once the steps whose order can't matter (false: try every order)
    };

    // Something that some order of play gets and another can miss for good.
    struct Lockout {
        Key thing;
        std::vector<std::string> moves;   // from a new game to a point where nothing can give it
        size_t closedBy = 0;              // the move after which it can't be got (an index into moves)
    };

    struct Result {
        size_t states = 0;     // different states visited
        size_t tries = 0;      // moves tried
        bool capped = false;   // stopped at `cap` states
        size_t cut = 0;        // ways not followed: 12 choices deep in a conversation, 8 conversations in a row, a trigger loop
        double seconds = 0;
        bool reduced = false;  // steps whose order can't matter were taken at once
        std::string whyEveryOrder;   // if not: why ("the effect "take_back" doesn't say what it changes")
        size_t sensitive = 0;  // things the order of play can matter for
        std::vector<std::set<Key>> ends;   // what has been got at each end: a point the player can't leave
        std::vector<Lockout> lockouts;     // one per thing, in the order of `watched`
        std::vector<Key> watched;          // what the search looked out for
    };

    static Result Run(const Setup& setup);

    // For --check: the place that gives the thing, then what was missed and
    // how ("npcs.json: NPC 103 on T then: the clue "early" can be missed for
    // good: ... talk to NPC 105 on T").
    static std::string Describe(const Lockout& lockout, const StoryIndex& index, const std::string& root);
};
