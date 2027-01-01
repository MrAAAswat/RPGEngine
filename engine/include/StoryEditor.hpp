#pragma once
// The story's edits as file changes: story.json's situations and flag registry,
// SituationReached triggers in triggers.json, and a flag renamed in every file
// that names it. Pure: each function reads the files under `root` and says what
// they would become; nothing is written here (an EditJournal writes an Edit as
// one undo step, all files or none). Every change goes through JsonEdit, so the
// rest of each file keeps its bytes. The story panel is its user.
#include "StoryIndex.hpp"

#include <nlohmann/json.hpp>

#include <set>
#include <string>
#include <vector>

namespace StoryEditor {

struct FileChange {
    std::string path;            // absolute
    std::string before, after;   // the text it was made from ("" for a new file), and the new one
};
struct Edit {
    std::string what;                // for people and the undo history
    std::vector<FileChange> files;   // what to write; none, with `error`: refused
    std::string error;
    bool Ok() const { return error.empty() && !files.empty(); }
};

// A situation's field: "title", "about", "quest", "ends", "after" or "when".
// An empty value (null, "", [], false) takes the field away. An `after` that
// would close a circle is refused.
Edit SetSituation(const std::string& root, const std::string& id, const std::string& field,
                  const nlohmann::ordered_json& value);
// A new situation in `quest` ("" for none), coming after `after` ("" for none)
// and put after it in the file. Its id is made from the title (`id` says which).
// Without a story.json, makes one.
Edit NewSituation(const std::string& root, const std::string& title, const std::string& quest,
                  const std::string& after, std::string* id = nullptr);
// Takes a situation away, and its id from the `after` of others and from the
// flag registry. Refused while anything else names it (`index`: a condition, a trigger), an entry
// the game leaves out too.
Edit RemoveSituation(const std::string& root, const StoryIndex& index, const std::string& id);

// The situations, in file order, that can be put in the `after` of `id`: not
// itself, not one there already, and none that comes after it.
std::vector<std::string> PossibleBefore(const std::string& root, const std::string& id);

// The triggers of triggers.json waiting for `situation` to be reached, as written.
std::vector<nlohmann::ordered_json> ReachedTriggers(const std::string& root, const std::string& situation);
// A trigger on SituationReached for `situation`, with no effects yet (`id` says which).
Edit NewReachedTrigger(const std::string& root, const std::string& situation, std::string* id = nullptr);
// A trigger's field: "if", "then" or "once" (an empty value takes "if" or "once" away).
Edit SetTrigger(const std::string& root, const std::string& id, const std::string& field,
                const nlohmann::ordered_json& value);

// A flag's entry in story.json's registry: what it means and the situation it
// belongs to ("" for none); the names it had before stay. Makes the entry (and
// story.json) if there is none.
Edit SetFlag(const std::string& root, const std::string& name, const std::string& about,
             const std::string& situation);
// A new flag (`index`: nothing may use the name yet): its registry entry and,
// in the same step, its first use: set when `situation` is reached (added to
// the first trigger waiting for it, or a new one), or waited for in its `when`.
enum class FirstUse { NONE, SET_WHEN_REACHED, WAITED_FOR };
Edit NewFlag(const std::string& root, const StoryIndex& index, const std::string& name, const std::string& about,
             const std::string& situation, FirstUse use);
// Renames a flag in every file that names it (`index`'s uses of it) and in the
// registry, whose "was" gets the old name so saves made before carry over. Refused while an entry
// the game leaves out names it where the index doesn't see it (StoryIndex::BrokenNaming).
Edit RenameFlag(const std::string& root, const StoryIndex& index, const std::string& from, const std::string& to);

// Whether `name` can be an id: letters, digits and _.
bool IsName(const std::string& name);
// An id made from a title: lower case, words joined by _, not one of `taken`;
// from `otherwise` if the title has no letter an id can have.
std::string IdFrom(const std::string& title, const std::set<std::string>& taken, const std::string& otherwise = "situation");

// What every editor that makes an Edit needs (EndingEditor is another).
namespace Detail {
Edit Refused(std::string why);
// One file's change, as an Edit; refused if nothing changed.
Edit One(const std::string& what, const std::string& path, const std::string& before, const std::string& after);
// A file's text; "" if it doesn't exist. False if it can't be read.
bool Read(const std::string& path, std::string& text);
// A new data file: {"$schema": ... (if the schema is there), "<list>": [], ...}.
std::string NewFile(const std::string& root, const std::string& schema, const std::vector<std::string>& lists);
// Why `name` can't change hands now: an entry the game leaves out names it, where the index may not see it. "" if none does.
std::string BrokenNaming(const StoryIndex& index, const std::string& topic, const std::string& name);
}  // namespace Detail

}  // namespace StoryEditor
