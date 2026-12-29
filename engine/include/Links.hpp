#pragma once
// Symbolic links and Windows' junctions. The standard library on Windows (MinGW) follows them without
// saying so, and doesn't see one that leads nowhere.
#include <filesystem>

namespace Links {

bool IsLink(const std::filesystem::path& path);
bool LeadsNowhere(const std::filesystem::path& path);   // a link to a place that isn't there

// Where a file or folder really is, every link on the way followed; as an ordinary path (no "\\?\").
// Of one that isn't there: its absolute path, no link followed.
std::filesystem::path RealPath(const std::filesystem::path& path);

}  // namespace Links
