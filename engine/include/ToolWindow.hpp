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

// For rows of widgets that wrap when their window is narrow: SameLine, with
// `gap` (-1: the style's), if an item `width` wide still fits on this line.
void SameLineIfFits(float width, float gap = -1.0f);
float CheckWidth(const char* label);    // a checkbox's or a radio button's, with its label
float ButtonWidth(const char* label);

// ImGui::InputText for a std::string, as long as it gets. `flags`: ImGuiInputTextFlags.
bool Input(const char* label, std::string& text, int flags = 0);

// Everything the game's data files say, for its letters (SystemFont::Add).
std::string DataText(const std::string& resources);

}  // namespace ToolWindow
