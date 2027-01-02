#pragma once
// The story view alone (RPGEngine --story-view): a window that shows only the
// Story panel (StoryPanel), with no map. The studio (--map-view) docks the
// same panel next to the map. A tool window like the map viewer: its own event
// loop and ImGui.
#include <string>

class StoryViewer {
public:
    struct Shot {
        std::string file;     // "" = a normal window; otherwise draw hidden, save this PNG and return
        std::string select;   // select this first: "situation:solved", "flag:met_ta1", or a block's name
        bool edit = false;    // EDIT on
        bool editCopy = false;   // even in a Resources folder a build copied (--edit-copy)
        std::string form;     // open this form (StoryPanel::OpenForm): situation, flag, rename, remove
        int width = 0, height = 0;   // the picture's size; 0 = the window's own
        bool simple = false;  // simple mode: plain words, no files (as the studio's View > Simple mode)
    };
    // Exit code: 0, 1 if the window or the PNG fails, 2 if `select` names nothing or `form` can't open.
    int Run(const Shot& shot);
};

int RunStoryViewer(const StoryViewer::Shot& shot);
