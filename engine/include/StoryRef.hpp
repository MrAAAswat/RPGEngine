#pragma once
// A place in the content, written "kind:id#/pointer":
//   npc:101#/then/0/set_flag      an entry of a data file's list, found by its id
//   trigger:first_clue#/if
//   situation:solved#/when/0      an entry of story.json's situations (quest: of its quests)
//   data:case.json#/proof/1       a whole data file, for files the engine doesn't know
//   map:StartLab#/4/3             a map's props layer, row 4, column 3
// The pointer (a JSON pointer inside the entry) may be left out. Story tools
// record where each thing is set and read with these, and an editor can jump to one.
#include <optional>
#include <string>

struct StoryRef {
    std::string kind;      // npc, dialogue, trigger, zone, item, prop, tile, situation, quest, data or map
    std::string id;        // the entry's id, the file name (data) or the map name (map)
    std::string pointer;   // "" or "/..."

    std::string Text() const;
    // nullopt if `text` isn't "kind:id[#/pointer]".
    static std::optional<StoryRef> Parse(const std::string& text);

    // The same place, one step further in: Child("then"), Child(0).
    StoryRef Child(const std::string& key) const;
    StoryRef Child(size_t index) const;

    struct Place {
        std::string file;      // relative to the Resources folder: "data/npcs.json", "maps/X_props.csv"
        std::string pointer;   // a JSON pointer into the file (for a map: "/row/column")
    };
    // Where it is under `root` (a Resources folder). Reads the file to find
    // the entry; nullopt if the kind is unknown or there is no such entry.
    std::optional<Place> Resolve(const std::string& root) const;

    bool operator==(const StoryRef& o) const { return kind == o.kind && id == o.id && pointer == o.pointer; }
    bool operator<(const StoryRef& o) const { return Text() < o.Text(); }
};
