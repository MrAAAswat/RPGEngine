#pragma once
// The map editor's keyboard shortcuts as one table: the keys themselves, the
// tools' tooltips, the Keys window and the first-run guide all read it, so a key
// is named in one place. Pure: keys are names ("S", "Left", "Delete"), which the
// editor's panel turns into ImGui's.
#include <optional>
#include <string>
#include <vector>

namespace EditorKeys {

enum class Action {
    SELECT_TOOL, PLACE_TOOL, GROUND_TOOL, WALLS_TOOL, WARP_TOOL, ZONES_TOOL,
    UNDO, REDO, COPY, PASTE, REMOVE, FRAME, PUT_AWAY,   // (not DELETE: a macro of windows.h)
    NUDGE_LEFT, NUDGE_RIGHT, NUDGE_UP, NUDGE_DOWN,
};

struct Shortcut {
    Action action;
    std::string key;            // "S", "Z", "Left", "Delete", "Escape"
    bool ctrl = false, shift = false;
    std::string what;           // "the Select tool", for the Keys window
};

// Every shortcut, in the order the Keys window lists them. An action may have
// two (Ctrl+Y and Ctrl+Shift+Z redo); a key with its modifiers has one action.
const std::vector<Shortcut>& Table();
bool IsTool(Action action);
// How the first shortcut of `action` is written: "S", "Ctrl+Z"; "" if it has none.
std::string KeyOf(Action action);
// The action of `key` with these modifiers, if any.
std::optional<Action> Find(const std::string& key, bool ctrl, bool shift);
// "Ctrl+Shift+Z"
std::string Written(const Shortcut& shortcut);

// The studio's first-run guide: four cards, which name keys from the table.
struct GuideCard {
    std::string title, text;
};
std::vector<GuideCard> Guide();

}  // namespace EditorKeys
