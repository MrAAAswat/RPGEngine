#pragma once
// The rules of the map editor's Zones tool: what a press on a zone holds (an
// edge or a corner to drag, or the whole zone to move), the zone a drag makes,
// and zones.json with a zone added, moved or resized, renamed or taken away.
// Renaming a zone also renames it in the triggers that wait for it (their
// "zone"), in the same step, so nothing is left naming the old one. Pure
// functions on the files' text; MapViewerModel writes them through its journal.
#include "Zones.hpp"

#include <glm/vec2.hpp>
#include <nlohmann/json.hpp>

#include <string>
#include <vector>

namespace ZoneEditor {

// What a press on a zone holds: the edges it drags (a corner holds two), or MOVE.
enum Grip : int { NONE = -1, MOVE = 0, LEFT = 1, RIGHT = 2, TOP = 4, BOTTOM = 8 };

// The zone of `map` that holds `cell`: the smallest (the first in the file among
// equals); nullptr if none does.
const Zone* At(const std::vector<Zone>& zones, const std::string& map, glm::ivec2 cell);
// What a press at `point` (in cells: 2.5 is the middle of cell 2) holds of `zone`: the
// edges within `near` cells of it, inside or out (a zone too small for that keeps its
// middle third for MOVE); inside and away from the edges, MOVE; else NONE.
int GripAt(const Zone& zone, glm::vec2 point, float near = 0.3f);
// `zone` once what `grip` holds is dragged from `from` to `to` (points in cells), by whole
// cells: a dragged edge stops a cell before the opposite one.
Zone Dragged(const Zone& zone, int grip, glm::vec2 from, glm::vec2 to);
// The zone a drag from cell `a` to cell `b` makes (both corners in it).
Zone Spanning(const std::string& id, const std::string& map, glm::ivec2 a, glm::ivec2 b);

// "zone", else "zone_2", "zone_3"...: an id no zone of `zones` has.
std::string FreeId(const std::vector<Zone>& zones);
// "" if `id` can name a zone (letters, digits and _) that no zone but `except` has; else why not.
std::string IdProblem(const std::string& id, const std::vector<Zone>& zones, const std::string& except = "");
// The zones of a zones.json text: id, map and cells (as Zones::Define reads them, wrong ones left out).
std::vector<Zone> ZonesIn(const std::string& zonesText);
// The ids of the triggers that wait for zone `id` (on ZoneEntered with that "zone"), in file order.
std::vector<std::string> UsedBy(const nlohmann::json& triggers, const std::string& id);
// "used by 1 trigger: ink_on_the_floor"; "no trigger waits for it yet"
std::string UsedByText(const std::vector<std::string>& triggers);
// "3x3 at 0,2 of Class12F"
std::string Where(const Zone& zone);

// What a change does to the files: each one's text after it ("" = unchanged), the step's
// words, or why it can't be made (then neither file is written). No error and no text:
// nothing to change.
struct Edit {
    std::string zones, triggers;
    std::string what, error;
};
// `zonesText` and `triggersText` are the files as they are ("" for one that isn't there);
// `mapW` x `mapH` the size of the zone's map. A new zones.json starts with `schema` as its
// "$schema", if one is given.
Edit Add(const std::string& zonesText, const Zone& zone, int mapW, int mapH, const std::string& schema = "");
// The zone `id` moved or resized to `to`'s cells; its id and map stay.
Edit Change(const std::string& zonesText, const std::string& id, const Zone& to, int mapW, int mapH);
Edit Rename(const std::string& zonesText, const std::string& triggersText, const std::string& from, const std::string& to);
// Taken out of zones.json; the triggers that wait for it are named in `what`, not changed.
Edit Remove(const std::string& zonesText, const std::string& triggersText, const std::string& id);

}  // namespace ZoneEditor
