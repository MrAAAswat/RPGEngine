#pragma once
// Remembered choices: a flag an answer sets as it is picked, for whatever asks about it later.
// It is an ordinary flag (a set_flag in the answer's "then"), listed in story.json with what it
// means and "choice": true. The remembered answers of one question shut each other out: each one's
// "then" also clears the others' flags, so that the last answer counts. Pure; the Story panel
// writes the edits.
#include "DialogueEditor.hpp"
#include "StoryEditor.hpp"
#include "StoryIndex.hpp"

#include <string>
#include <vector>

namespace RememberedChoices {

using StoryEditor::Edit;

// A flag that says an answer was picked.
struct Memory {
    std::string flag;
    std::string node;   // the node that sets it, if the answer itself doesn't
    bool own = false;   // a step of the answer's own "then", under no "if": its tick can be taken off
};
// What remembers the answer `choice` of a node: the flags its "then" sets, and those the nodes it
// leads to set, up to the next question. A flag that every answer there sets isn't about this one.
std::vector<Memory> Of(const DialogueGraph& graph, const std::string& node, size_t choice);

// The tick set: the answer gets a flag of its own ("picked_burn_it", `flag`), listed in story.json.
Edit Remember(const std::string& root, const StoryIndex& index, const std::string& tree, const std::string& node, size_t choice,
              std::string* flag = nullptr);
// The tick taken off: the answer no longer sets it, and the others no longer clear it. Refused
// while something asks about it, naming what.
Edit Forget(const std::string& root, const StoryIndex& index, const std::string& tree, const std::string& node, size_t choice,
            const std::string& flag);

// The answer taken away, and with it what only it remembered: the flag's entry, and the others'
// clearing of it. Refused while something else asks about that, naming what: it would wait for good.
Edit RemoveAnswer(const std::string& root, const StoryIndex& index, const std::string& tree, const std::string& node, size_t choice);
// An edit of a conversation that may change an answer's words or its question's: what Remember
// wrote about its flags follows them, as long as nobody wrote something else there.
Edit KeepWords(const std::string& root, Edit edit, const std::string& tree);

// What asks about a flag itself (not what that leads to in turn).
std::vector<StoryIndex::Entry> Asking(const StoryIndex& index, const std::string& flag);

}  // namespace RememberedChoices
