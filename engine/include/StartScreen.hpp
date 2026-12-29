#pragma once
// The Studio's start screen: a tool window (ToolWindow) over StartScreenModel. Its own loop and
// ImGui; no game is loaded in this program, each opens in one of its own.
#include <string>

struct StartScreenShot {
    std::string file;    // --screenshot: drawn hidden, saved as this PNG, then the program ends
    std::string form;    // --form new, export (the first game's)
    int width = 0, height = 0;   // of the window; 0: as it opens
};

// `starter`: the folder new games are copied from. Returns the exit code.
int RunStartScreen(const std::string& starter, const StartScreenShot& shot);
