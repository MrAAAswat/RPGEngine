#pragma once
// The system's window for choosing a folder.
#include <string>

struct SDL_Window;

namespace FolderDialog {

// False on a Linux without zenity or kdialog: the path is typed then.
bool Available();
// Waits until a folder is chosen: its path, "" if the window was closed. `at`: the folder it
// opens in, or the nearest one above it that exists.
std::string Choose(SDL_Window* owner, const std::string& title, const std::string& at);

}  // namespace FolderDialog
