#pragma once
// What a player sees when the effect `ending` asks for endings of story.json
// (Story has them): which of those asked for are shown, in which order, and
// their pages as sheets that fit the screen. No SDL: EndingScreen draws them.
#include "Story.hpp"

#include <functional>
#include <string>
#include <vector>

// One screenful of an ending.
struct EndingSheet {
    std::string id, title;           // of the ending
    std::vector<std::string> rows;   // "" is an empty row; none: only the title is shown
    bool over = false;               // the ending ends the game (the same on each of its sheets)
};

namespace Endings {

// Of the endings asked for (in that order): each after which the player goes
// on, once, and then the first that ends the game, so that none of the others
// is lost. A `once` ending already shown is left out.
std::vector<const StoryEnding*> ToShow(const Story& story, const std::vector<std::string>& asked);

// Their sheets, each page's words chosen by what holds now. `wrap` puts '\n'
// where a line is too wide; a page of more than `rowsPerSheet` rows goes on on
// the next sheet. An ending with nothing to say has one sheet, its title.
std::vector<EndingSheet> Sheets(const std::vector<const StoryEnding*>& endings, const Rules& rules, const GameContext& game,
                                size_t rowsPerSheet, const std::function<std::string(const std::string&)>& wrap);

// Whether its title may be all there is to show: no page has words whatever the
// answers to what the pages ask (too many questions to try: false).
bool MayBeSilent(const StoryEnding& ending);

}  // namespace Endings

// The effect ending: ID, and the name source "ending". It only asks the
// screen (ActionScreen::ShowEnding); nothing is shown in the middle of a step.
void RegisterEndingRules(Rules& rules, const Story& story, ActionScreen& screen);
