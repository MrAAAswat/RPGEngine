#pragma once
// Where the story stands in a running game, for the developer overlay's Story
// pane: the situations of story.json reached so far, those that could come
// next (their `after` all reached) with what their `when` still lacks, in
// words, and those still waiting for other situations. Pure.
//
// The pane's "set up" buttons put the game in a situation: the story search
// (StorySearch, with ways) finds a way to it from a new game, and SetUp makes
// the game hold what it holds at the end of that way (its flags, items,
// money and every module: what was found, which once-only triggers fired,
// which situations were reached), as loading a save made there would. No
// events: what the way already did isn't done again.
#include "GameContext.hpp"
#include "Rules.hpp"
#include "Story.hpp"
#include "StorySearch.hpp"

#include <map>
#include <string>
#include <vector>

struct StoryStatus {
    struct Situation {
        std::string id, title, quest;
        bool ends = false;
        std::vector<std::string> waitingFor;   // situations of its `after` not reached yet
        std::vector<std::string> missing;      // the conditions of its `when` that don't hold, in words
        std::vector<std::string> holding;      // those that do
    };
    std::vector<Situation> reached;   // in file order
    std::vector<Situation> next;      // not reached, every `after` reached: only its `when` is missing
    std::vector<Situation> later;     // not reached, and waiting for other situations too
};

// `rules`: the game's (those the story's `when` were parsed with).
StoryStatus StoryStatusNow(const Story& story, const Rules& rules, const GameContext& game);

namespace StoryStatusTools {

// The story search's way to each situation of the game in ResourcePaths::Root()
// (a few seconds; items.json loaded), and why there is none to the others.
struct Ways {
    std::map<std::string, StorySearch::Way> ways;
    std::map<std::string, std::string> noWay;
    double seconds = 0;
};
Ways FindWays();

// Makes `game` hold what `way` ends with (see above), then reaches the
// situations that now hold, without events. Returns a problem, or "".
std::string SetUp(GameContext& game, const Rules& rules, const StorySearch::Way& way);

}  // namespace StoryStatusTools
