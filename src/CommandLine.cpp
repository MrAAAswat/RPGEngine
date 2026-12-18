#include "CommandLine.hpp"

#include <algorithm>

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
