#include "StudioArgs.hpp"

#include "GameFile.hpp"

#include <algorithm>
#include <filesystem>
#include <set>

namespace fs = std::filesystem;

namespace StudioArgs {

namespace {
std::string Absolute(const std::string& path, const std::string& caller) {
    std::string out = (fs::u8path(caller) / fs::u8path(path)).lexically_normal().generic_u8string();
    while (out.size() > 1 && out.back() == '/' && out[out.size() - 2] != ':') out.pop_back();
    return out;
}
}  // namespace

Call Read(const std::vector<std::string>& args, const std::string& caller) {
    static const std::set<std::string> pathAfter = {"--script", "--out", "--overlay-shot", "--screenshot", "--import", "--to"};
    // Tools whose arguments without a "--" are paths, not names.
    static const std::set<std::string> pathTools = {"--check", "--schema", "--story-report", "--story-scripts", "--compare-dumps",
                                                    "--new", "--export"};
    Call call;
    bool paths = false, out = false;
    std::string script;
    for (size_t i = 0; i < args.size(); ++i) {
        const std::string& arg = args[i];
        if (arg == "--game" || pathAfter.count(arg)) {
            if (i + 1 == args.size() || args[i + 1].empty()) {
                call.error = arg + " needs a " + (arg == "--game" ? "game's folder" : "path");
                return call;
            }
            const std::string path = Absolute(args[++i], caller);
            if (arg == "--game") {
                call.game = path;
                continue;
            }
            if (arg == "--script") script = path;
            out |= arg == "--out";
            call.args.insert(call.args.end(), {arg, path});
        } else if (arg.rfind("--", 0) == 0) {
            if (pathTools.count(arg)) paths = true;
            call.args.push_back(arg);
            if (arg == "--title" && i + 1 < args.size()) call.args.push_back(args[++i]);   // never a path
            else if (arg == "--max-pixels" && i + 1 < args.size()) call.args.push_back(args[++i]);
        } else {
            // A map may be named by its file: --map-view maps/Room1_props.csv
            const bool file = paths || arg.find('/') != std::string::npos || arg.find('\\') != std::string::npos ||
                              (arg.size() > 4 && arg.compare(arg.size() - 4, 4, ".csv") == 0);
            const bool ref = !paths && i > 0 && (args[i - 1] == "--reveal" || args[i - 1] == "--select");   // npc:101#/then
            call.args.push_back(file && !ref && !arg.empty() ? Absolute(arg, caller) : arg);
        }
    }
    if (!script.empty() && !out)
        call.args.insert(call.args.end(), {"--out", Absolute("playtest/" + fs::u8path(script).stem().u8string(), caller)});
    return call;
}

std::string ResourcesOf(const std::string& folder, std::string& error) {
    std::error_code ec;
    if (!fs::is_directory(fs::u8path(folder), ec)) {
        error = "there is no folder " + folder;
        return "";
    }
    if (GameFile::Exists(folder + "/Resources")) return folder + "/Resources";
    // The Resources itself: its parent is the game's folder.
    if (GameFile::Exists(folder) && fs::u8path(folder).filename() == "Resources") return folder;
    error = folder + " isn't a game's folder: it has no Resources/data/game.json";
    return "";
}

}  // namespace StudioArgs
