#pragma once
// What the studio's panels share (the window of --map-view, where the map
// editor and the story view are docked side by side): the Resources folder,
// the map shown and its files, the game's rules, and two things a panel can
// ask for: to show a place of the content on the map (Reveal), and to play the
// game from a cell. The story view alone (--story-view) has no map: `model`
// is null there, and Reveal says so.
#include "StoryRef.hpp"

#include <glm/vec2.hpp>

#include <functional>
#include <optional>
#include <string>
#include <vector>

class MapViewerModel;
namespace ContentTools {
class GameRuleSet;
}

// A place on the maps: a map, and some of its cells (none: the whole map).
struct MapPlace {
    std::string map;
    std::vector<glm::ivec2> cells;
};

class EditorContext {
public:
    std::string root;                                  // the Resources folder
    MapViewerModel* model = nullptr;                   // the map shown; null: no map in this window
    const ContentTools::GameRuleSet* game = nullptr;   // the game's rules, if loaded
    std::function<void(const MapPlace&)> show;         // shows a place on the map (Reveal's last step)
    std::function<void(const std::string& map, glm::ivec2 cell)> play;   // Play from here; empty: not here
    bool simple = false;   // simple mode: plain words, no ids, file names or JSON (View > Simple mode)

    // Shows where `ref` is on the maps. False, with `why`, if it has no place
    // on a map, or there is no map in this window.
    bool Reveal(const StoryRef& ref, std::string& why);
    // Whether `ref` is of a kind that can have a place on a map (PlaceOf may still say no).
    static bool MayHavePlace(const StoryRef& ref);

    // Where `ref` is, read from the files under `root`:
    //   npc:ID            every cell the NPC stands on, in map `prefer` if it is
    //                     there, else in the first map (by name) that has it
    //   zone:ID           its rectangle (zones.json)
    //   map:NAME#/row/col that cell; map:NAME the whole map
    //   trigger:ID        the map its event names, with the cell (x, y) or zone it names
    //   dialogue:ID       where the first NPC whose "dialogue" it is stands
    // nullopt, with `why`, for anything else.
    static std::optional<MapPlace> PlaceOf(const std::string& root, const StoryRef& ref, const std::string& prefer,
                                           std::string& why);
};
