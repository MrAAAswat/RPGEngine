#pragma once
// The endings of story.json as file changes: an ending made, changed and taken away, its
// pages, and the places that lead to it: a step {"ending": ID} in what talking to somebody
// does, in an answer of a conversation, or in a trigger. Pure, as StoryEditor: each function
// reads the files under `root` and says what they would become, as one undo step.
#include "DialogueEditor.hpp"
#include "StoryEditor.hpp"

#include <nlohmann/json.hpp>

#include <string>
#include <vector>

namespace EndingEditor {

using StoryEditor::Edit;

// A new ending with one page that has no words yet; the game is over after it. Its id is
// made from the title (`id` says which). Makes story.json if there is none.
Edit New(const std::string& root, const std::string& title, std::string* id = nullptr);
Edit SetTitle(const std::string& root, const std::string& id, const std::string& title);
// The player goes on after it (shown the first time only, until SetOnce says otherwise), or the game is over.
Edit SetGoOn(const std::string& root, const std::string& id, bool goOn);
Edit SetOnce(const std::string& root, const std::string& id, bool once);
// Refused while something leads to it, saying what.
Edit Remove(const std::string& root, const StoryIndex& index, const std::string& id);

// Its pages, by their place. Fields: "lines", "if" (conditions; none takes "else" away with it) and "else".
Edit AddPage(const std::string& root, const std::string& id);
Edit SetPage(const std::string& root, const std::string& id, size_t page, const std::string& field, const nlohmann::ordered_json& value);
Edit RemovePage(const std::string& root, const std::string& id, size_t page);
Edit MovePage(const std::string& root, const std::string& id, size_t page, int by);

// It happens when the player talks to somebody, picks an answer, walks into a zone, comes
// to a map, gets an item, or reaches a situation.
enum class When { TALK, ANSWER, ZONE, MAP, ITEM, MOMENT };
struct Place {
    When when = When::TALK;
    int npc = 0;                    // TALK
    std::string dialogue, node;     // ANSWER: the tree, the node with the question,
    size_t choice = 0;              //         and the answer's place in it
    std::string name;               // ZONE, MAP, ITEM, MOMENT: which
    nlohmann::ordered_json onlyIf;  // conditions; null: none. An answer has its own "if", which isn't this.
};
// Makes the place lead to the ending. The step goes before everything else talking to them
// (or the answer) does, so that nothing done there changes what `onlyIf` asks; of several
// endings, those with an `onlyIf` come before those without. The last four kinds make a trigger.
Edit AddPlace(const std::string& root, const std::string& id, const Place& place);

// A step somewhere that asks for the ending.
struct Found {
    StoryRef where;     // the step: npc:104#/then/0/ending
    std::string label;  // for people, as StoryIndex has it
    bool live = true;   // false: on somebody who stands on no map
    bool known = false;   // it is one of the places above: `place` says which
    Place place;
    bool removable = false;   // RemovePlace can take it away
    bool movable = false;     // others stand beside it, on the same person: MovePlace
    // Why it never comes from there, whoever gets there:
    std::string endedBy;       // an ending that always ends the game first, among the steps before it
    bool warpedAway = false;   // it stands on a person whose conversation AlwaysWarps
};
std::vector<Found> Places(const std::string& root, const StoryIndex& index, const std::string& id);

// Takes the step away: it stands alone, or in an "if" that does nothing else. A list
// of steps with nothing left goes too, and so does a trigger. Refused for anything else.
Edit RemovePlace(const std::string& root, const std::string& id, const StoryRef& where);
// Whether something in a conversation (its entry in dialogues.json) takes the player to another
// map: what talking to that person does then doesn't happen, an ending neither.
bool CanWarp(const nlohmann::ordered_json& conversation);
// Whether every way through it does.
bool AlwaysWarps(const DialogueGraph& conversation);

// Of several endings on one person, puts this one before the one before it (by -1) or after the next (1).
Edit MovePlace(const std::string& root, const std::string& id, const StoryRef& where, int by);

}  // namespace EndingEditor
