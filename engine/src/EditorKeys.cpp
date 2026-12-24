#include "EditorKeys.hpp"

namespace EditorKeys {

const std::vector<Shortcut>& Table() {
    static const std::vector<Shortcut> table = {
        {Action::SELECT_TOOL, "S", false, false, "the Select tool: click to select, drag a rectangle over the floor"},
        {Action::PLACE_TOOL, "P", false, false, "the Place tool, with the palette's choice"},
        {Action::GROUND_TOOL, "G", false, false, "the Ground tool: paint floor tiles"},
        {Action::WALLS_TOOL, "W", false, false, "the Walls tool: block cells"},
        {Action::WARP_TOOL, "D", false, false, "the Warp tool: join a door to another map's"},
        {Action::ZONES_TOOL, "Z", false, false, "the Zones tool: drag out an area that triggers can wait for"},
        {Action::UNDO, "Z", true, false, "undo the last change"},
        {Action::REDO, "Y", true, false, "redo it"},
        {Action::REDO, "Z", true, true, "redo it"},
        {Action::COPY, "C", true, false, "copy what is selected, with its own walls"},
        {Action::PASTE, "V", true, false, "take what was copied in hand: click where its top-left corner goes"},
        {Action::REMOVE, "Delete", false, false, "delete what is selected"},
        {Action::FRAME, "F", false, false, "show all of what is selected (or the whole map)"},
        {Action::PUT_AWAY, "Escape", false, false, "put away what is in hand, and select nothing"},
        {Action::NUDGE_LEFT, "Left", false, false, "move what is selected a cell left"},
        {Action::NUDGE_RIGHT, "Right", false, false, "a cell right"},
        {Action::NUDGE_UP, "Up", false, false, "a cell up"},
        {Action::NUDGE_DOWN, "Down", false, false, "a cell down"},
    };
    return table;
}

bool IsTool(Action action) {
    switch (action) {
    case Action::SELECT_TOOL:
    case Action::PLACE_TOOL:
    case Action::GROUND_TOOL:
    case Action::WALLS_TOOL:
    case Action::WARP_TOOL:
    case Action::ZONES_TOOL: return true;
    default: return false;
    }
}

std::string Written(const Shortcut& shortcut) {
    return std::string(shortcut.ctrl ? "Ctrl+" : "") + (shortcut.shift ? "Shift+" : "") + shortcut.key;
}

std::string KeyOf(Action action) {
    for (const auto& s : Table())
        if (s.action == action) return Written(s);
    return "";
}

std::optional<Action> Find(const std::string& key, bool ctrl, bool shift) {
    for (const auto& s : Table())
        if (s.key == key && s.ctrl == ctrl && s.shift == shift) return s.action;
    return std::nullopt;
}

std::vector<GuideCard> Guide() {
    const std::string tools = KeyOf(Action::SELECT_TOOL) + " Select, " + KeyOf(Action::PLACE_TOOL) + " Place, " +
                              KeyOf(Action::GROUND_TOOL) + " Ground, " + KeyOf(Action::WALLS_TOOL) + " Walls, " +
                              KeyOf(Action::WARP_TOOL) + " Warp and " + KeyOf(Action::ZONES_TOOL) + " Zones";
    return {
        {"The studio",
         "The map is in the middle; the story has a tab of its own, and around them are the palette, the inspector, "
         "the problems and the history. Drag a tab to put it somewhere else (View > Reset the layout puts them back).\n\n"
         "Scroll to zoom, drag with the right or the middle mouse button to move the map, and click a cell to see what "
         "is there. Right-click one to play the game from it."},
        {"Editing",
         "Turn on EDIT to change the map. Every change is saved in the map's files at once; " + KeyOf(Action::UNDO) +
             " takes it back, and the History tab lists every step.\n\nThe tools have a key each: " + tools + "."},
        {"The palette",
         "People, props, items and floor tiles, each in a tab, by name. Drag one onto the map, or click it and then "
         "click cells. + New person... and + New prop... make new ones."},
        {"Selecting",
         "With Select, click something to see it in the Inspector, or drag over the floor to select everything in a "
         "rectangle (Shift+drag starts one anywhere). Drag what is selected to move it, or move it a cell with the "
         "arrow keys; " + KeyOf(Action::REMOVE) + " takes it away, " + KeyOf(Action::COPY) + " copies it, " +
             KeyOf(Action::PASTE) + " puts a copy down, and " + KeyOf(Action::FRAME) + " shows all of it.\n\n"
         "Problems are marked on the map: red for errors, yellow for warnings. Help > Keys lists every key."},
    };
}

}  // namespace EditorKeys
