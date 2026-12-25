#include "CommandLine.hpp"

#include <algorithm>

namespace {
bool IsCell(const std::string& text) {   // up to 4 digits, a comma, up to 4 digits
    const size_t comma = text.find(',');
    if (comma == std::string::npos) return false;
    for (const std::string& n : {text.substr(0, comma), text.substr(comma + 1)})
        if (n.empty() || n.size() > 4 || n.find_first_not_of("0123456789") != std::string::npos) return false;
    return true;
}
}  // namespace

std::pair<int, int> ParseCell(const std::string& text) {
    return {std::stoi(text), std::stoi(text.substr(text.find(',') + 1))};
}

std::optional<std::pair<int, int>> ParseWindowSize(const std::string& text) {
    const size_t x = text.find_first_of("xX");
    if (x == std::string::npos) return std::nullopt;
    int size[2];
    const std::string parts[2] = {text.substr(0, x), text.substr(x + 1)};
    for (int i = 0; i < 2; ++i) {
        const std::string& n = parts[i];
        if (n.empty() || n.size() > 5 || n.find_first_not_of("0123456789") != std::string::npos) return std::nullopt;
        size[i] = std::stoi(n);
        if (size[i] < 1 || size[i] > 16384) return std::nullopt;
    }
    return std::make_pair(size[0], size[1]);
}

bool ParseCellRect(const std::string& text, std::pair<int, int>& a, std::pair<int, int>& b) {
    const size_t colon = text.find(':');
    const std::string first = text.substr(0, colon), second = colon == std::string::npos ? first : text.substr(colon + 1);
    if (!IsCell(first) || !IsCell(second)) return false;
    a = ParseCell(first);
    b = ParseCell(second);
    return true;
}

ParsedArgs ParseCommandLine(const std::vector<std::string>& args, const std::vector<ToolSpec>& specs) {
    ParsedArgs out;
    if (args.empty()) return out;
    const auto spec = std::find_if(specs.begin(), specs.end(), [&](const ToolSpec& s) { return s.tool == args[0]; });
    if (spec == specs.end()) return out;
    out.tool = spec->tool;
    auto fail = [&](const std::string& problem) {
        out.error = out.tool + ": " + problem;
        return out;
    };
    for (size_t i = 1; i < args.size(); ++i) {
        const std::string& arg = args[i];
        if (spec->boolFlags.count(arg)) {
            out.flags[arg] = "";
        } else if (spec->valueFlags.count(arg)) {
            const bool given = i + 1 < args.size() && args[i + 1].rfind("--", 0) != 0;
            const std::string value = given ? args[++i] : "";
            if (arg == "--scale") {
                if (value.size() != 1 || value[0] < '1' || value[0] > '8') return fail("--scale needs a number 1..8");
            } else if (arg == "--camera" || arg == "--at") {
                if (!IsCell(value)) return fail(arg + " needs a cell, such as 12,7");
            } else if (arg == "--prop" || arg == "--tile") {
                if (value.empty() || value.size() > 6 || value.find_first_not_of("0123456789") != std::string::npos)
                    return fail(arg + " needs an id, such as 564");
            } else if (arg == "--tool") {
                if (value != "select" && value != "place" && value != "ground" && value != "walls" && value != "warp" && value != "zone")
                    return fail("--tool needs one of select, place, ground, walls, warp, zone");
            } else if (arg == "--bench") {
                if (value.empty() || value.size() > 4 || value.find_first_not_of("0123456789") != std::string::npos ||
                    std::stoi(value) < 1)
                    return fail("--bench needs a number of rounds, 1..9999, such as 20");
            } else if (arg == "--select" && !value.empty() && value[0] >= '0' && value[0] <= '9') {
                std::pair<int, int> a, b;
                if (!ParseCellRect(value, a, b)) return fail("--select needs cells, such as 3,3:8,6, or a story id");
            } else if (arg == "--max-pixels") {
                if (value.empty() || value.size() > 9 || value.find_first_not_of("0123456789") != std::string::npos)
                    return fail("--max-pixels needs a number of pixels, such as 200");
            } else if (value.empty()) {
                return fail(arg + " needs a value");
            }
            out.flags[arg] = value;
        } else if (arg.rfind("--", 0) == 0) {
            return fail("unknown option " + arg);
        } else if (static_cast<int>(out.positional.size()) == spec->maxPositional) {
            return fail("unexpected argument \"" + arg + "\"");
        } else {
            out.positional.push_back(arg);
        }
    }
    if (static_cast<int>(out.positional.size()) < spec->minPositional) return fail("missing argument");
    return out;
}
