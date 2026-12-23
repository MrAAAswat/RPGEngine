#pragma once
// Starting another program without waiting for it: the map viewer runs the
// game this way ("Play from here"). No SDL.
#include <string>
#include <vector>

namespace ProcessLauncher {

// The file of the program that is running (UTF-8); "" if it can't be found.
std::string SelfPath();

// Starts `program` with `args` and returns at once; the program goes on after
// this one ends. Its output and errors go to `logFile` (made, or emptied).
// Returns "" when it started, else why not.
std::string Launch(const std::string& program, const std::vector<std::string>& args, const std::string& logFile);

// `arg` as one argument of a Windows command line (CommandLineToArgvW's rules).
std::string QuoteArgument(const std::string& arg);

}  // namespace ProcessLauncher
