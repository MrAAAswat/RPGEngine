#pragma once
// A folder's or program's name made from a game's title, one that Windows and Linux both take.
#include <string>

namespace FileNames {

// `title` without what a file name can't have on Windows (<>:"/\|?*, control characters, a dot or space at
// the end, a device's name such as CON), at most 60 characters, letters of any kind kept. "" if nothing is left.
std::string For(const std::string& title);

}  // namespace FileNames
