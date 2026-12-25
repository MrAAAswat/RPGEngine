#pragma once
// Arguments of the command-line tools that take options:
//   TOOL [positional]... [--flag [value]]...
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

struct ToolSpec {
    std::string tool;   // "--map-image"
    int minPositional, maxPositional;
    std::set<std::string> boolFlags, valueFlags;
};

struct ParsedArgs {
    std::string tool;   // "" if the first argument isn't one of the tools
    std::vector<std::string> positional;
    std::map<std::string, std::string> flags;   // boolean flags that were given have the value ""
    std::string error;                          // "--map-image: --scale needs a number 1..8"
};

// `args` without the program's name. "--scale" must be a whole number 1..8;
// "--camera" and "--at" must be a cell, "X,Y"; "--prop" and "--tile" an id;
// "--select" a story id or, if it starts with a digit, cells: "X,Y:X,Y" or "X,Y".
ParsedArgs ParseCommandLine(const std::vector<std::string>& args, const std::vector<ToolSpec>& specs);
// "12,7" as (12, 7). Only for values ParseCommandLine accepted.
std::pair<int, int> ParseCell(const std::string& text);
// "3,3:8,6" as the corners (3, 3) and (8, 6); "3,3" as (3, 3) twice. False if it is neither.
bool ParseCellRect(const std::string& text, std::pair<int, int>& a, std::pair<int, int>& b);
// --window: "1920x1080" as (1920, 1080); nothing unless both are whole numbers 1..16384.
std::optional<std::pair<int, int>> ParseWindowSize(const std::string& text);
