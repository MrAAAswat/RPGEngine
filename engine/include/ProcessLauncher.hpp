#pragma once
// Starting another program without waiting for it: the map viewer runs the
// game this way ("Play from here"). No SDL.
#include "Job.hpp"

#include <memory>
#include <string>
#include <vector>

namespace ProcessLauncher {

// The file of the program that is running (UTF-8); "" if it can't be found.
std::string SelfPath();

// What this program was started with that a copy of it needs too, to be on the same game
// ({"--game", FOLDER} in the Studio); main sets it.
void SetSelfArguments(std::vector<std::string> args);
const std::vector<std::string>& SelfArguments();
// Starts this program again, with those arguments and `args`.
std::string LaunchSelf(const std::vector<std::string>& args, const std::string& logFile);

// Starts `program` with `args` and returns at once; the program goes on after
// this one ends. Its output and errors go to `logFile` (made, or emptied).
// Returns "" when it started, else why not.
std::string Launch(const std::string& program, const std::vector<std::string>& args, const std::string& logFile);

// The same, but asked now and then whether it has ended. What it writes to stdout goes to
// `outputFile`, to stderr to `outputFile`.err (both made, or emptied). Null, with `error`, if it
// didn't start. The program goes on when the Job is dropped or this program ends.
std::unique_ptr<Job> Run(const std::string& program, const std::vector<std::string>& args, const std::string& outputFile,
                         std::string& error);

// `arg` as one argument of a Windows command line (CommandLineToArgvW's rules).
std::string QuoteArgument(const std::string& arg);

}  // namespace ProcessLauncher
