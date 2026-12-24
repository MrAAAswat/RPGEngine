#pragma once
// Changing a file someone else may be editing too: nothing is written unless
// the file still holds what was read, and it is replaced in one step, so a
// crash never leaves half a file.
#include <string>

namespace SafeFile {
enum class Result {
    DONE,
    CHANGED,   // the file no longer holds `expected`; nothing was written
    FAILED     // it couldn't be read or written; `error` says why
};
// The file's bytes; false if it can't be read.
bool Read(const std::string& path, std::string& bytes);
// A file that isn't there holds "": with `expected` "" it is made.
Result Replace(const std::string& path, const std::string& expected, const std::string& bytes, std::string& error);
// Takes the file away if it still holds `expected` (one that isn't there holds "").
Result Remove(const std::string& path, const std::string& expected, std::string& error);
}  // namespace SafeFile
