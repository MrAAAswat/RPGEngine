#pragma once
// "Look at the page": a play script that starts a new game, makes what an ending's pages ask
// about hold or not, asks for the ending and gives the player the game (the command `play`).
// The Story panel writes it and starts the game with it, as PlayFromHere's.
#include "Story.hpp"

#include <map>
#include <set>
#include <string>
#include <vector>

namespace LookAtPage {

// What its pages ask about, each thing once.
struct Asked {
    std::set<std::string> flags;
    std::map<std::string, int> items;   // and the most they ask for
    std::vector<std::string> others;    // conditions nobody can tick ("situation noon"): they are as in a new game
};
Asked AskedBy(const StoryEnding& ending);

// What is ticked: each of the others asked about is cleared, or taken away.
struct Ticks {
    std::set<std::string> flags, items;
};

enum class End {
    PLAY,    // `play`: the player has the game, with the page up
    CHECK,   // expect the page and what was ticked, and dump: for a script CI runs
};
// `atStart`: a new game comes to this ending by itself (OverAtStart), so nothing can be done before its page.
std::string Script(const StoryEnding& ending, const Ticks& ticks, End end = End::PLAY, bool atStart = false);
std::string FileName(const std::string& ending);   // "ending_home.play"

// The ending a new game comes to as it starts and that ends it, or "": no other page can be
// looked at then. It plays the triggers that standing there on the first map sets off (of the game
// in ResourcePaths::Root(), from its files).
std::string OverAtStart();

}  // namespace LookAtPage
