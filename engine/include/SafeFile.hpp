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
Result Replace(const std::string& path, const std::string& expected, const std::string& bytes, std::string& error);
}  // namespace SafeFile
