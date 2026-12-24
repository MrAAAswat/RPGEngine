#pragma once
// What the tool windows (the map viewer, the story view) share: the window
// PTSD opens, made ready for a tool, and the frame drawn last saved as a PNG.
#include <string>

struct SDL_Window;

namespace ToolWindow {

// PTSD's window, hidden if `hidden` (for a screenshot), resizable down to
// 640x400, and leaving no imgui.ini behind. Null if there is no window.
SDL_Window* Prepare(bool hidden);
// The frame drawn last, before it is shown, as a PNG at `path` (its folder
// made if needed). False, with `error`, if it can't be written.
bool SaveFrame(const std::string& path, std::string& error);

}  // namespace ToolWindow
