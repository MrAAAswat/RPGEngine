#include "App.hpp"
#include "CommandLine.hpp"
#include "ContentTools.hpp"
#include "EditorBench.hpp"
#include "ItemDatabase.hpp"
#include "ColorGradePass.hpp"
#include "DevOverlay.hpp"
#include "DevPanes.hpp"
#include "Core/Context.hpp"
#include "GameInput.hpp"
#include "GameSettings.hpp"
#include "GameWindow.hpp"
#include "FramePacer.hpp"
#include "ScreenTarget.hpp"
#include "StepInput.hpp"
#include "MapCatalog.hpp"
#include "MapViewer.hpp"
#include "StoryViewer.hpp"
#include "StartScreen.hpp"
#include "StoryScript.hpp"
#include "StudioArgs.hpp"
#include "FriendlyErrors.hpp"
#include "GameExport.hpp"
#include "GameFile.hpp"
#include "GameFolder.hpp"
#include "ProcessLauncher.hpp"
#include "Playtest.hpp"
#include "RenderStats.hpp"
#include "PngIO.hpp"
#include "ResourcePaths.hpp"
#include "RuleForm.hpp"
#include "Util/Input.hpp"
#include "Util/Time.hpp"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

#include <SDL.h>
#include <spdlog/sinks/base_sink.h>
#include <spdlog/sinks/stdout_color_sinks.h>
#include <spdlog/spdlog.h>

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <mutex>
#include <optional>
#include <random>
#include <set>
#include <string>
#include <tuple>
#include <vector>

namespace fs = std::filesystem;

namespace {

// Two programs are made for games without C++ (games/data/CMakeLists.txt): the
// Studio, and the player an exported game is started with. The others hold one game.
#if defined(RPGENGINE_STUDIO)
constexpr bool IS_STUDIO = true, IS_PLAYER = false;
#elif defined(RPGENGINE_PLAYER)
constexpr bool IS_STUDIO = false, IS_PLAYER = true;
#else
constexpr bool IS_STUDIO = false, IS_PLAYER = false;
#endif

void Usage() {
    if (IS_PLAYER) {
        std::cerr << "usage: " << fs::u8path(ProcessLauncher::SelfPath()).stem().u8string()
                  << " [--window WxH] [--script FILE.play [--out DIR] [--hidden]]\n";
        return;
    }
    if (IS_STUDIO)
        std::cerr << "RPGEngine Studio. Without options it opens its start screen (a picture of it: --screenshot FILE\n"
                     "[--form new|export] [--window WxH]). RPGEngineStudio --game FOLDER, then nothing to play that game, or one of these\n"
                     "(without the word RPGEngine); FOLDER is the game's own, with its Resources folder in it.\n"
                     "RPGEngineStudio --export FOLDER --to OUT [--anyway] [--simple]  checks that game and makes a folder in OUT\n"
                     "to give to somebody, who can play it without the Studio (--anyway: also with problems; --simple: they are said in plain words).\n"
                     "RPGEngineStudio --new FOLDER [--title T]  makes a new game there (the title: the folder's name).\n\n";

    std::cerr << "usage: RPGEngine [--no-grade] [--window WxH] [--overlay] [--overlay-pane NAME] [--script FILE.play [--out DIR] [--hidden] [--perf] [--overlay-shot PNG]]\n"
                 "       RPGEngine --check [RESOURCES_DIR] [--full] | --schema OUT_DIR | --story-report [FILE.md] | --map-text MAP\n"
                 "       RPGEngine --map-image MAP|FILE|all [--out PATH] [--scale 1..8] [--plain] [--no-grade] [--camera X,Y]\n"
                 "       RPGEngine --map-palette [--out FILE] [--scale 1..8] [--no-grade]\n"
                 "       RPGEngine --compare-dumps BEFORE_DIR AFTER_DIR [--max-pixels N]\n"
                 "       RPGEngine --map-view MAP|FILE [--edit|--edit-copy] [--select ID|X,Y:X,Y] [--reveal REF]\n"
                 "                 [--screenshot FILE [--at X,Y [--person|--play]] [--camera X,Y] [--prop ID|--tile ID] [--tool NAME]\n"
                 "                 [--state start|F1,F2] [--guide] [--form game]] [--simple] [--import DIR|PNG] | --bench N\n"
                 "                 (the Studio opens the map a new game starts on if none is named)\n"
                 "       RPGEngine --story-view [--edit|--edit-copy] [--select ID] [--simple]\n"
                 "                 [--screenshot FILE [--form NAME] [--window WxH]]\n"
                 "       RPGEngine --story-script SITUATION [--out FILE] [--play] | --story-scripts DIR [--play]\n"
                 "  --check         check all game content; prints file: where: problem as it finds them (exit 1 if any),\n"
                 "                  then warnings, then what one order of play can miss for good (exit 3: no problems,\n"
                 "                  but not everything was checked; exit 2: no such folder; --full: play the story as far\n"
                 "                  as it takes)\n"
                 "  --schema        write JSON Schemas for npcs.json and triggers.json (editor autocomplete)\n"
                 "  --story-report  where every flag, item (and clue, ...) is set and read, as Markdown\n"
                 "  --story-script  a play script from a new game to a situation of story.json, checking what the\n"
                 "                  game then holds (--play: ending with the game in the player's hands)\n"
                 "  --story-scripts one such script per situation, into DIR\n"
                 "  --map-text      print a map as text with a legend of NPCs, items and warps\n"
                 "  --map-image     draw a map as a PNG (mapview/<Map>.png) with its walls, doors, warps and ids\n"
                 "  --map-palette   draw every id that can be placed on a map (mapview/palette.png)\n"
                 "  --map-view      the studio: the map, redrawn when its files are saved, with docked panels\n"
                 "                  (palette, inspector, problems, history, the story view; View menu)\n"
                 "  --edit          open it ready to paint ground and place props and walls (every change is saved in the map's CSV)\n"
                 "  --edit-copy     the same, in a Resources folder a build copied (the next build overwrites it)\n"
                 "  --camera X,Y    outline what the screen shows with the player at that cell\n"
                 "  --at X,Y        point at that cell in the screenshot, as clicking it does\n"
                 "  --person        (with --at) the person window of the NPC there\n"
                 "  --play          (with --at) that cell's Play from here menu (right-click a cell)\n"
                 "  --state         the map at a moment of the story: start, or the flags set by then\n"
                 "  --bench N       no window: time N edits and undos (a wall on one cell) on a copy of the map\n"
                 "  --story-view    a window with the story's situations as blocks on a timeline (story.json),\n"
                 "                  or what the data says without one; reads the files again when they are saved\n"
                 "  --select ID     (story view, or the studio's Story panel) that block or thing selected:\n"
                 "                  situation:solved, flag:met_ta1; dialogue:ID opens that conversation on the canvas\n"
                 "                  (dialogue:ID#/nodes/NODE with that node selected)\n"
                 "  --select X,Y:X,Y  (studio, with --edit) what the rectangle between those cells holds selected,\n"
                 "                  as dragging it out with the Select tool does\n"
                 "  --guide         (studio, with --screenshot) the first-run guide open, which a screenshot leaves out\n"
                 "  --tool NAME     (studio, with --screenshot) that editing tool: select, place, ground, walls, warp or zone;\n"
                 "                  with --at, the zone tool selects the zone there\n"
                 "  --simple        (studio, story view) simple mode: plain words, no ids, file names or JSON words\n"
                 "  --import WHERE  (studio, editing) the Import pictures form open with the PNGs of a folder or a file\n"
                 "  --edit          (story view) ready to change the story: every change is saved in its file at once\n"
                 "                  (--edit-copy: in a Resources folder a build copied, as for the map)\n"
                 "  --form NAME     (story view, with --screenshot) that form open: situation, flag, rename (a flag\n"
                 "                  selected), remove (a situation selected), node (a conversation open)\n"
                 "                  (studio, with --screenshot) game: its title and menu, for a game with a game.json\n"
                 "  --reveal REF    (studio) show where a place of the story is on the map: npc:101, zone:hall,\n"
                 "                  trigger:ID, dialogue:ID, map:NTUT#/12/30\n"
                 "  --no-grade  draw without the colour grade in data/display.json\n"
                 "  --window  the window's size for this run, such as 1920x1080 (the picture stays 1280x720,\n"
                 "            scaled into it; also with --script, whose dumps don't change)\n"
                 "  --script  play the script instead of reading the keyboard (see include/PlayScript.hpp)\n"
                 "  --out     where dumps and report.txt go (default: playtest/<script name>)\n"
                 "  --hidden  hide the window during the run\n"
                 "  --perf    time every frame and add a PERF line (mean, p50, p95, max ms) to report.txt\n"
                 "  --overlay the developer overlay shown (F1 hides it): frame times, drawing, flags, events;\n"
                 "            in a Debug build F1 shows it anyway, except in a scripted run. Never in a dump\n"
                 "  --overlay-pane NAME  the overlay shown with only that pane open: Story, Events, ...\n"
                 "  --overlay-shot PNG  (with --script; means --overlay) the last frame, overlay and all, as a PNG\n"
                 "  --compare-dumps  compare the PNG dumps of two runs (e.g. playtest/ copied before a change);\n"
                 "                   exit 1 if a pair differs in more than --max-pixels pixels (default 0)\n";
}

// Sends what the game logs at error level or above to the script's runner, for
// as long as this lives.
class ScriptErrorSink : public spdlog::sinks::base_sink<std::mutex> {
public:
    explicit ScriptErrorSink(Playtest& playtest) : m_Playtest(playtest) {}

protected:
    void sink_it_(const spdlog::details::log_msg& message) override {
        m_Playtest.Logged(std::string(message.payload.data(), message.payload.size()));
    }
    void flush_() override {}

private:
    Playtest& m_Playtest;
};

class ScriptErrors {
public:
    explicit ScriptErrors(Playtest& playtest) : m_Sink(std::make_shared<ScriptErrorSink>(playtest)) {
        m_Sink->set_level(spdlog::level::err);
        spdlog::default_logger()->sinks().push_back(m_Sink);
    }
    ~ScriptErrors() {
        auto& sinks = spdlog::default_logger()->sinks();
        sinks.erase(std::remove(sinks.begin(), sinks.end(), m_Sink), sinks.end());
    }
    ScriptErrors(const ScriptErrors&) = delete;
    ScriptErrors& operator=(const ScriptErrors&) = delete;

private:
    spdlog::sink_ptr m_Sink;
};

// Log lines go to stderr for as long as this lives, not to stdout.
class LogToStderr {
public:
    LogToStderr() : m_Sinks(spdlog::default_logger()->sinks()) {
        spdlog::default_logger()->sinks() = {std::make_shared<spdlog::sinks::stderr_color_sink_mt>()};
    }
    ~LogToStderr() { spdlog::default_logger()->sinks() = m_Sinks; }
    LogToStderr(const LogToStderr&) = delete;
    LogToStderr& operator=(const LogToStderr&) = delete;

private:
    std::vector<spdlog::sink_ptr> m_Sinks;
};

void SetEnv(const char* name, const std::string& value) {
#ifdef _WIN32
    _putenv_s(name, value.c_str());
#else
    setenv(name, value.c_str(), 1);
#endif
}

void SetUserDir(const fs::path& dir) { SetEnv("RPGENGINE_USER_DIR", dir.u8string()); }

bool WriteText(const fs::path& path, const std::string& text) {
    std::ofstream f(path, std::ios::binary);
    f << text;
    return static_cast<bool>(f);
}

// Content tools: no window. Returns the exit code, or -1 if `argv` isn't a tool.
int RunContentTool(int argc, char** argv) {
    if (argc < 2) return -1;
    const ParsedArgs map = ParseCommandLine(
        std::vector<std::string>(argv + 1, argv + argc),
        {{"--map-image", 1, 1, {"--plain", "--no-grade"}, {"--out", "--scale", "--camera"}},
         {"--map-palette", 0, 0, {"--no-grade"}, {"--out", "--scale"}},
         // The Studio opens a game's start map if none is named.
         {"--map-view", IS_STUDIO ? 0 : 1, 1, {"--edit", "--edit-copy", "--person", "--play", "--guide", "--simple"},
          {"--screenshot", "--at", "--camera", "--prop", "--tile", "--state", "--bench", "--select", "--reveal", "--tool",
           "--import", "--form"}},
         {"--check", 0, 1, {"--full"}, {}},
         {"--compare-dumps", 2, 2, {}, {"--max-pixels"}},
         {"--story-script", 1, 1, {"--play"}, {"--out"}},
         {"--story-scripts", 1, 1, {"--play"}, {}},
         {"--story-view", 0, 0, {"--edit", "--edit-copy", "--simple"}, {"--select", "--screenshot", "--form", "--window"}}});
    if (!map.error.empty()) { std::cerr << map.error << '\n'; return 2; }
    if (map.tool == "--map-image") return ContentTools::MapImageCommand(map, std::cout);
    if (map.tool == "--map-palette") return ContentTools::MapPaletteCommand(map, std::cout);
    if (map.tool == "--check") {
        if (!map.positional.empty()) {   // before anything reads the root
            const std::string& dir = map.positional[0];
            std::error_code ec;
            if (!fs::is_directory(fs::u8path(dir), ec)) {   // the root would be the program's own folder
                std::cerr << "there is no folder " << (dir.empty() ? "\"\"" : dir) << '\n';
                return 2;
            }
            SetEnv("RPGENGINE_RESOURCE_DIR", dir);
        }
        return ContentTools::CheckCommand(map, std::cout);
    }
    if (map.tool == "--compare-dumps") return ContentTools::CompareDumpsCommand(map, std::cout);
    if (map.tool == "--story-script" || map.tool == "--story-scripts") return StoryScript::Command(map, std::cout);
    if (map.tool == "--story-view") {   // a window, but no game
        StoryViewer::Shot shot;
        if (const auto it = map.flags.find("--screenshot"); it != map.flags.end()) shot.file = it->second;
        if (const auto it = map.flags.find("--select"); it != map.flags.end()) shot.select = it->second;
        if (const auto it = map.flags.find("--form"); it != map.flags.end()) shot.form = it->second;
        shot.editCopy = map.flags.count("--edit-copy") > 0;
        shot.edit = map.flags.count("--edit") > 0 || shot.editCopy || !shot.form.empty();
        shot.simple = map.flags.count("--simple") > 0;
        if (const auto it = map.flags.find("--window"); it != map.flags.end()) {   // a form longer than the window
            const auto size = ParseWindowSize(it->second);
            if (!size || shot.file.empty()) {
                std::cerr << "--story-view: --window WxH is for a --screenshot, such as 1280x1000" << std::endl;
                return 2;
            }
            std::tie(shot.width, shot.height) = *size;
        }
        return RunStoryViewer(shot);
    }
    if (map.tool == "--map-view") {   // has a window, but no game
        auto flag = [&](const char* name) { return map.flags.count(name) ? map.flags.at(name) : ""; };
        const std::string target = map.positional.empty() ? "" : map.positional[0];
        if (target.empty() && (!IS_STUDIO || map.flags.count("--bench"))) {
            std::cerr << "--map-view: needs a map" << std::endl;
            return 2;
        }
        if (map.flags.count("--bench")) {   // no window: the edit path's times, on a copy
            const auto names = ContentTools::MapNames();
            const std::string name = ContentTools::MapTargetName(target, names);
            if (name.empty()) {
                std::cerr << "map-view: " << ContentTools::NotAMap(target, names) << std::endl;
                return 2;
            }
            const BenchResult result = EditorBench::Run(ResourcePaths::Root(), name, std::stoi(flag("--bench")));
            if (!result.error.empty()) {
                std::cerr << "map-view --bench: " << result.error << std::endl;
                return 1;
            }
            std::cout << EditorBench::Report(result) << std::endl;
            return result.pixelsDiffer == 0 ? 0 : 1;
        }
        MapViewer::Shot shot;
        shot.file = flag("--screenshot");
        shot.camera = !flag("--camera").empty();
        const std::string cell = shot.camera ? flag("--camera") : flag("--at");
        if (!flag("--prop").empty()) shot.prop = std::stoi(flag("--prop"));
        if (!flag("--tile").empty()) shot.tile = std::stoi(flag("--tile"));
        if (map.flags.count("--state")) {   // "start", or flags: met_ta1,questioned_professor
            std::set<std::string> flags;
            if (flag("--state") != "start")
                for (const auto& f : ArgValue::Split(flag("--state"), ',')) flags.insert(f);
            shot.state = flags;
        }
        shot.person = map.flags.count("--person") > 0;
        shot.play = map.flags.count("--play") > 0;
        shot.guide = map.flags.count("--guide") > 0;
        shot.select = flag("--select");
        shot.reveal = flag("--reveal");
        shot.tool = flag("--tool");
        shot.simple = map.flags.count("--simple") > 0;
        shot.import = flag("--import");
        shot.form = flag("--form");
        if ((shot.person || shot.play) && (shot.file.empty() || cell.empty())) {
            std::cerr << "--map-view: --person and --play go with --at and --screenshot" << '\n';
            return 2;
        }
        if (shot.file.empty() && (!cell.empty() || shot.prop != 0 || shot.tile >= 0 || !shot.tool.empty() || !shot.form.empty())) {
            std::cerr << "--map-view: --at, --camera, --prop, --tile, --tool and --form go with --screenshot" << '\n';
            return 2;
        }
        if (!cell.empty()) std::tie(shot.x, shot.y) = ParseCell(cell);
        const bool editCopy = map.flags.count("--edit-copy") > 0;
        return RunMapViewer(target, shot,
                            editCopy || map.flags.count("--edit") > 0 || shot.prop != 0 || shot.tile >= 0 || shot.person ||
                                !shot.tool.empty() || !shot.import.empty() || !shot.form.empty(),
                            editCopy);
    }

    const std::string tool = argv[1];
    const std::string arg = argc > 2 ? argv[2] : "";
    if (tool != "--schema" && tool != "--story-report" && tool != "--map-text") return -1;
    if (argc > 3) { Usage(); return 2; }

    ItemDatabase::Load(ResourcePath("/data/items.json"));
    const ContentTools::GameRuleSet rules;
    if (tool == "--schema") {
        if (arg.empty()) { Usage(); return 2; }
        std::error_code ec;
        fs::create_directories(fs::u8path(arg), ec);
        bool ok = true;
        std::string names;
        for (const auto& [file, schema] : ContentTools::AllSchemas(rules)) {
            ok = ok && WriteText(fs::u8path(arg) / fs::u8path(file + ".schema.json"), schema.dump(2) + "\n");
            names += (names.empty() ? "" : ", ") + file;
        }
        std::cout << (ok ? "wrote the schemas (" + names + ") to " : "could not write to ") << arg << std::endl;
        return ok ? 0 : 1;
    }
    if (tool == "--story-report") {
        const std::string report = ContentTools::StoryReport(rules);
        if (arg.empty()) std::cout << report;
        else if (!WriteText(fs::u8path(arg), report)) { std::cerr << "could not write " << arg << '\n'; return 1; }
        return 0;
    }
    // --map-text
    if (arg.empty()) { Usage(); return 2; }
    std::string error;
    const std::string text = ContentTools::MapText(arg, error);
    if (!error.empty()) { std::cerr << error << '\n'; return 1; }
    std::cout << text;
    return 0;
}

// The Studio and the player use only their own folder's shaders, never the source
// tree's (as the other programs do as a last resort): a missing file must show here.
fs::path UseOwnAssets() {
    const fs::path own = fs::u8path(ProcessLauncher::SelfPath()).parent_path();
    SetEnv("PTSD_ASSETS_DIR", (own / "ptsd-assets").u8string());
    return own;
}

// Says why the game can't be played: on stderr, and in a window for somebody who has no console.
void SayWhyNot(const std::vector<std::string>& problems, bool scripted) {
    std::string text;
    for (const auto& p : problems) text += p + "\n";
    std::cerr << text;
    if (!scripted) SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "This game can't start", text.c_str(), nullptr);
}

// What stops a game without C++ from starting at all.
std::vector<std::string> WhyCantStart() {
    std::vector<std::string> problems;
    std::error_code ec;
    for (const char* shader : {"Base.vert", "Base.frag"}) {
        const std::string file = std::string(std::getenv("PTSD_ASSETS_DIR")) + "/shaders/" + shader;
        if (!fs::is_regular_file(fs::u8path(file), ec)) problems.push_back("A file of the program is missing: " + file);
    }
    const std::string& root = ResourcePaths::Root();
    const GameFile game = GameFile::Load(root, problems);
    if (!game.start.map.empty())
        for (const char* layer : {"_ground.csv", "_props.csv"}) {
            if (fs::is_regular_file(fs::u8path(root + "/maps/" + game.start.map + layer), ec)) continue;
            problems.push_back("The map a new game starts on, " + game.start.map + ", isn't there (maps/" + game.start.map + layer + ")." +
                               (IS_STUDIO ? " Edit the game, right-click a cell and choose \"The game starts here\"." : ""));
            break;
        }
    if (!problems.empty()) problems.push_back("(in " + root + ")");
    return problems;
}

// The Studio by itself. `args`: none, or what draws a picture of it. -1 if they are something else.
int StartScreenCommand(const std::vector<std::string>& args, const fs::path& own) {
    StartScreenShot shot;
    for (size_t i = 0; i < args.size(); ++i) {
        const std::string value = i + 1 < args.size() ? args[i + 1] : "";
        if (args[i] == "--screenshot" && !value.empty()) shot.file = value;
        else if (args[i] == "--form" && (value == "new" || value == "export")) shot.form = value;
        else if (const auto size = ParseWindowSize(value); args[i] == "--window" && size)
            std::tie(shot.width, shot.height) = *size;
        else return -1;
        ++i;
    }
#ifdef _WIN32
    DWORD process = 0;   // alone on its console: Windows made it for a double click
    if (GetConsoleProcessList(&process, 1) == 1) FreeConsole();
#endif
    ResourcePaths::SetUserFolder("RPGEngine Studio");
    return RunStartScreen((own / "starter").u8string(), shot);
}

// --export FOLDER --to OUT [--anyway] [--simple], in the Studio.
ParsedArgs ParseExport(const std::vector<std::string>& args) {
    ParsedArgs out = ParseCommandLine(args, {{"--export", 1, 1, {"--anyway", "--simple"}, {"--to"}}});
    if (out.error.empty() && !out.tool.empty() && out.flags.count("--to") == 0) out.error = "--export: --to FOLDER is missing: where it goes";
    return out;
}

std::string OneLine(std::string text) {
    std::replace_if(text.begin(), text.end(), [](char c) { return c == '\n' || c == '\r'; }, ' ');
    return text;
}

// What --check checks, a line each on stdout: a problem, "warning: ..." or "note: ...".
// `simple`: in plain words, as the studio's simple mode says them. Returns how many problems.
size_t CheckForExport(bool simple) {
    std::vector<std::string> ignored;
    const MapCatalog catalog = MapCatalog::Load(ResourcePaths::Root(), ignored);
    const FriendlyErrors::Words words = FriendlyErrors::WordsOf(catalog);
    size_t problems = 0;
    const auto print = [&](const ContentTools::Finding& f) {
        const bool problem = f.severity == ContentTools::Finding::Severity::PROBLEM;
        problems += problem ? 1 : 0;
        std::string text = f.Text();
        if (simple) {
            // A map's file becomes the map's name.
            const size_t layer = f.file.size() > 4 && f.file.compare(f.file.size() - 4, 4, ".csv") == 0 ? f.file.rfind('_') : std::string::npos;
            text = FriendlyErrors::Plain(layer == std::string::npos ? text : f.message, words);
            if (const std::string map = f.file.substr(0, layer); layer != std::string::npos && text.find(map) == std::string::npos)
                text += " (on the map " + map + ")";
        }
        std::cout << (problem ? "" : "warning: ") << OneLine(text) << std::endl;   // seen at once
    };
    ContentTools::CheckAll(print);
    if (problems > 0) return problems;
    const ContentTools::StoryCheck search = ContentTools::SearchStory(StorySearch::CAP, StorySearch::CHECK_MOVES);
    for (const auto& w : search.warnings) print(ContentTools::MakeFinding(ContentTools::Finding::Severity::WARNING, w));
    if (!search.unchecked.empty()) {
        std::string why;
        for (const auto& u : search.unchecked) why += (why.empty() ? ": " : "; ") + u;
        std::cout << "note: not every way through the story was tried" << (simple ? "" : OneLine(why)) << std::endl;
    }
    return 0;
}

// The game's content is checked first. Stdout has a line for each problem, then "warning: ..." and
// "note: ..." lines, and last "exported to <folder>"; why it can't be done is one line on stderr.
// The start screen reads all of these.
int RunExport(const std::vector<std::string>& args) {
    spdlog::default_logger()->sinks().clear();   // until LogToStderr puts them back: stderr is for that one line
    const ParsedArgs asked = ParseExport(args);
    if (const auto problems = WhyCantStart(); !problems.empty()) {
        std::string why;
        for (size_t i = 0; i + 1 < problems.size(); ++i) why += (i ? "; " : "") + problems[i];   // the last says where
        std::cerr << "not exported: this game can't start: " << OneLine(why) << '\n';
        return 1;
    }
    const std::string into = asked.flags.at("--to");   // looked at before the check, which can take a while
    if (const std::string why = GameExport::WhyNotInto(ResourcePaths::Root(), into); !why.empty()) {
        std::cerr << "not exported: " << OneLine(why) << '\n';
        return 1;
    }
    if (CheckForExport(asked.flags.count("--simple") > 0) > 0 && asked.flags.count("--anyway") == 0) {
        std::cerr << "not exported: the check found problems (--anyway exports the game with them)\n";
        return 1;
    }
    const std::string self = ProcessLauncher::SelfPath();
    const fs::path own = fs::u8path(self).parent_path();
    const GameExport::From from{ResourcePaths::Root(), (own / ("RPGEnginePlayer" + fs::u8path(self).extension().u8string())).u8string(),
                                (own / "ptsd-assets" / "shaders").u8string(), (own / "licences").u8string()};
    std::vector<std::string> errors;   // none: WhyCantStart read it too
    const GameExport::Result result = GameExport::Export(from, GameFile::Load(from.resources, errors), into);
    if (!result.error.empty()) {
        std::cerr << "not exported: " << OneLine(result.error) << '\n';
        return 1;
    }
    for (const auto& note : result.notes) std::cout << "note: " << OneLine(note) << '\n';
    std::cout << "exported to " << result.folder << std::endl;
    return 0;
}

// RPGEngineStudio --new FOLDER [--title T]: a new game, copied from `starter/` beside the Studio.
int NewGameCommand(const StudioArgs::Call& call, const fs::path& own) {
    std::string folder, title;
    bool titled = false;
    for (size_t i = 0; i < call.args.size(); ++i) {
        const std::string& arg = call.args[i];
        std::string error;
        if (arg == "--title" && i + 1 < call.args.size()) {
            title = call.args[++i];
            titled = true;
        } else if (arg == "--title") {
            error = "--title needs the game's title";
        } else if (arg.rfind("--", 0) == 0 && arg != "--new") {
            error = "--new doesn't go with " + arg;
        } else if (arg != "--new") {
            if (!folder.empty()) error = "--new takes one folder (a path with spaces goes between quotes)";
            folder = arg;
        }
        if (!error.empty()) { std::cerr << error << '\n'; return 2; }
    }
    if (folder.empty() || !call.game.empty()) {
        std::cerr << (folder.empty() ? "--new needs a folder for the new game\n" : "--new doesn't go with --game\n");
        return 2;
    }
    if (!titled) title = fs::u8path(folder).filename().u8string();
    if (const std::string problem = GameFolder::New((own / "starter").u8string(), folder, title, std::random_device{}()); !problem.empty()) {
        std::cerr << problem << '\n';
        return 1;
    }
    std::vector<std::string> errors;
    const GameFile game = GameFile::Load(folder + "/Resources", errors);
    std::cout << "Made \"" << title << "\" in " << folder << "\n"
              << "Play it:  RPGEngineStudio --game \"" << folder << "\"\n"
              << "Edit it:  RPGEngineStudio --game \"" << folder << "\" --map-view " << game.start.map << " --edit" << std::endl;
    return 0;
}

// The Studio's --game and the player's folder, before anything reads a path. `args`: without the
// program's name; what is left of them for the rest of main. Returns an exit code, or -1 to go on.
int PrepareDataGame(std::vector<std::string>& args) {
    const fs::path own = UseOwnAssets();
    if (IS_PLAYER) {
        static const std::set<std::string> takesValue = {"--script", "--out", "--window"};
        for (size_t i = 0; i < args.size(); ++i)
            if (takesValue.count(args[i]) && i + 1 < args.size()) ++i;
            else if (args[i] != "--hidden") { Usage(); return 2; }
        SetEnv("RPGENGINE_RESOURCE_DIR", (own / "Resources").u8string());
        std::error_code ec;
        if (!fs::is_directory(own / "Resources", ec)) {   // the root would be another folder
            const bool scripted = std::find(args.begin(), args.end(), "--script") != args.end();
            SayWhyNot({"There is no Resources folder beside the program, in " + own.u8string()}, scripted);
            return 1;
        }
        return -1;
    }
    std::error_code ec;
    StudioArgs::Call call = StudioArgs::Read(args, fs::current_path(ec).u8string());
    if (!call.error.empty()) { std::cerr << call.error << '\n'; return 2; }
    args = call.args;
    if (!args.empty() && args[0] == "--export") {   // names its game itself
        ParsedArgs asked = ParseExport(args);
        if (asked.error.empty() && !call.game.empty()) asked.error = "--export FOLDER names the game: leave --game out";
        if (!asked.error.empty()) { std::cerr << asked.error << '\n'; return 2; }
        call.game = asked.positional[0];
    }
    if (std::find(args.begin(), args.end(), "--new") != args.end()) return NewGameCommand(call, own);
    if (call.game.empty()) {
        if (const int code = StartScreenCommand(args, own); code >= 0) return code;
        if (!args.empty() && (args[0] == "--compare-dumps" || args[0] == "--help")) return -1;   // needs no game
        std::cerr << args[0] << " needs a game: " << "RPGEngineStudio --game FOLDER ...\n";
        return 2;
    }
    std::string error;
    const std::string resources = StudioArgs::ResourcesOf(call.game, error);
    if (resources.empty()) { std::cerr << error << '\n'; return 2; }
    const fs::path folder = fs::u8path(resources).parent_path();
    SetEnv("RPGENGINE_RESOURCE_DIR", resources);
    // What the editor keeps (mapview/) and the author's own saves stay in the game's folder.
    fs::current_path(folder, ec);
    if (ec) { std::cerr << "can't work in " << folder.u8string() << ": " << ec.message() << '\n'; return 2; }
    if (!std::getenv("RPGENGINE_USER_DIR")) SetUserDir(folder / "mapview" / "saves");
    ProcessLauncher::SetSelfArguments({"--game", folder.u8string()});
    return -1;
}

// Prepares the run's folders; saves and settings go to <out>/user, starting empty.
bool PrepareOutDir(const fs::path& out) {
    std::error_code ec;
    fs::create_directories(out / "user", ec);
    if (ec) {
        std::cerr << "cannot create " << out.u8string() << ": " << ec.message() << "\n";
        return false;
    }
    for (const auto& entry : fs::directory_iterator(out / "user")) {
        const std::string name = entry.path().filename().u8string();
        if (name == "settings.json" || name.rfind("save_slot_", 0) == 0) fs::remove(entry.path(), ec);
    }
    SetUserDir(fs::absolute(out / "user"));
    return true;
}

// `perf`: the PERF line of --perf, or "".
void WriteReport(const Playtest& playtest, const fs::path& out, const std::string& scriptFile, const std::string& perf) {
    std::ofstream report(out / "report.txt");
    for (const auto& line : playtest.Report()) report << line << '\n';
    if (!perf.empty()) {
        report << perf << '\n';
        std::cout << perf << std::endl;
    }
    const std::string summary = playtest.Failures() == 0
                                    ? "PASSED " + scriptFile + " (" + std::to_string(playtest.Frame()) + " frames)"
                                    : "FAILED " + scriptFile + ": " + std::to_string(playtest.Failures()) +
                                          " problem(s), see " + (out / "report.txt").u8string();
    report << summary << '\n';
    std::cout << summary << std::endl;
    if (playtest.HandedOver()) {
        report << "PLAYING: the script handed the game to the player\n";
        std::cout << "PLAYING: the keyboard is yours now" << std::endl;
    }
}

}  // namespace

// Core::Context::Update without the wait for the next 1/60 s: a scripted run
// has its own frame time, so it can go as fast as it draws.
static void NextFrameAtOnce() {
    Util::Input::Update();
    SDL_GL_SwapWindow(SDL_GL_GetCurrentWindow());
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    Util::Time::Update();
}

// Real play: the same, and without vsync a wait until 1/60 s has gone since
// `frameStart` (as Core::Context::Update waits), so frames don't race.
static void NextFrame(bool wait, Uint64 frameStart) {
    Util::Input::Update();
    SDL_GL_SwapWindow(SDL_GL_GetCurrentWindow());
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    if (wait) {
        const double ms = static_cast<double>(SDL_GetPerformanceCounter() - frameStart) * 1000.0 /
                          static_cast<double>(SDL_GetPerformanceFrequency());
        if (ms < FramePacer::STEP_MS - 1.0) SDL_Delay(static_cast<Uint32>(FramePacer::STEP_MS - ms));
    }
    Util::Time::Update();
}

int main(int argc, char** argv) {
    std::vector<std::string> words(argv, argv + argc);
    std::vector<char*> pointers;
    if (IS_STUDIO || IS_PLAYER) {
        std::vector<std::string> args(words.begin() + (words.empty() ? 0 : 1), words.end());
        if (const int code = PrepareDataGame(args); code >= 0) return code;
        words.resize(1);
        words.insert(words.end(), args.begin(), args.end());
        for (auto& word : words) pointers.push_back(word.data());
        pointers.push_back(nullptr);
        argc = static_cast<int>(words.size());
        argv = pointers.data();
    }
    if (!IS_PLAYER) {
        // A tool's stdout is only its output (--story-script X > f.play runs).
        const LogToStderr logs;
        if (IS_STUDIO && argc > 1 && words[1] == "--export") return RunExport({words.begin() + 1, words.end()});
        if (const int code = RunContentTool(argc, argv); code >= 0) return code;
    }

    std::string scriptPath, outArg;
    std::optional<std::pair<int, int>> windowSize;
    std::string overlayShot, overlayPane;
    bool hidden = false, noGrade = false, perf = false, overlayAsked = false;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--script" && i + 1 < argc) scriptPath = argv[++i];
        else if (arg == "--out" && i + 1 < argc) outArg = argv[++i];
        else if (arg == "--hidden") hidden = true;
        else if (arg == "--no-grade") noGrade = true;
        else if (arg == "--perf") perf = true;
        else if (arg == "--window" && i + 1 < argc) {
            windowSize = ParseWindowSize(argv[++i]);
            if (!windowSize) {
                std::cerr << "--window needs a size such as 1920x1080, not \"" << argv[i] << "\"\n";
                return 2;
            }
        } else if (arg == "--overlay") overlayAsked = true;
        else if (arg == "--overlay-pane" && i + 1 < argc) {
            overlayPane = argv[++i];
            overlayAsked = true;
        } else if (arg == "--overlay-shot" && i + 1 < argc) {
            overlayShot = argv[++i];
            overlayAsked = true;
        }
        else { Usage(); return 2; }
    }

    if (IS_STUDIO || IS_PLAYER)
        if (const auto problems = WhyCantStart(); !problems.empty()) {
            SayWhyNot(problems, !scriptPath.empty());
            return 1;
        }

    std::unique_ptr<Playtest> playtest;
    std::optional<ScriptErrors> scriptErrors;   // after playtest: gone before it
    fs::path out;
    if (!scriptPath.empty()) {
        PlayScript script = LoadPlayScript(scriptPath);
        if (!script.errors.empty()) {
            for (const auto& error : script.errors) std::cerr << error << '\n';
            return 2;
        }
        out = outArg.empty() ? fs::path("playtest") / fs::u8path(scriptPath).stem() : fs::u8path(outArg);
        if (!PrepareOutDir(out)) return 2;
        playtest = std::make_unique<Playtest>(std::move(script), out.u8string());
        GameInput::SetSource(playtest.get());
        scriptErrors.emplace(*playtest);   // before the game starts, so its errors then count
    } else if (!outArg.empty() || hidden || perf || !overlayShot.empty()) {
        Usage();
        return 2;
    }

    GameWindow::PrepareDpi();
    auto context = Core::Context::GetInstance();
    // The game draws into a fixed virtual screen (PTSD's 1280x720), shown
    // scaled in a window of any size.
    const int virtualWidth = static_cast<int>(context->GetWindowWidth());
    const int virtualHeight = static_cast<int>(context->GetWindowHeight());
    GameWindow window(SDL_GL_GetCurrentWindow(), virtualWidth, virtualHeight);
    if (windowSize) window.SetSize(windowSize->first, windowSize->second);
    // PTSD shows its window on creation; hide it at once (it may flash).
    // Drawing and screenshots still happen in the hidden window.
    if (hidden) SDL_HideWindow(SDL_GL_GetCurrentWindow());
    Util::Logger::Init();
    Util::Logger::SetLevel(Util::Logger::Level::INFO);
    ResourcePaths::SetUserFolder(MakeGame()->SaveFolder());   // before anything reads a save or a setting
    // Real play: the window as settings.json says (a script's run starts with none).
    int startWidth = 0, startHeight = 0;   // the size it opened at, to keep a change the player makes
    if (!playtest) {
        GameSettings::Load();
        const DisplaySettings& display = GameSettings::Display();
        if (!windowSize) window.SetSize(display.width, display.height);
        window.RestoredSize(startWidth, startHeight);
        window.SetFullscreen(display.fullscreen);
    }
    // A scripted run changes the window only once the player has it (`play`).
    bool scriptHasIt = playtest != nullptr;
    GameSettings::SetDisplayHook([&](const DisplaySettings& display) {
        if (!scriptHasIt) window.Apply(display);
    });
    App app;
    ScreenTarget screen(virtualWidth, virtualHeight);
    app.SetScreenTarget(&screen);

    // The whole-screen colour grade (data/display.json), drawn after the game.
    std::vector<std::string> gradeErrors;
    ColorGrade grade = ColorGrade::Load(ResourcePath("/data/display.json"), gradeErrors);
    for (const auto& error : gradeErrors) LOG_ERROR("{}", error);
    if (noGrade) grade.mode = ColorGrade::Mode::NONE;
    ColorGradePass gradePass(grade);
    app.SetColorGradePass(&gradePass);

    // The developer overlay (DevOverlay): the engine's panes, drawn over the
    // frame after the script has checked it (see below).
#ifdef NDEBUG
    constexpr bool debugBuild = false;
#else
    constexpr bool debugBuild = true;
#endif
    DevOverlay overlay;
    overlay.SetState(DevOverlay::Initially(playtest != nullptr, overlayAsked, debugBuild));
    DevPanes::AddEnginePanes(overlay);
    if (!overlayPane.empty()) overlay.OpenOnly(overlayPane);
    DevStats devStats;
    const double devTicksPerMs = static_cast<double>(SDL_GetPerformanceFrequency()) / 1000.0;
    Uint64 lastFrameStart = 0;
    float lastWork = 0;   // ms the last frame took to update and draw the game

    if (playtest) SDL_GL_SetSwapInterval(0);
    else window.SetVsync(GameSettings::Display().vsync);
    // Real play: fixed 1/60 s steps, as many as real time asks for (FramePacer),
    // each seeing the keyboard through StepInput. A script runs one step a frame.
    FramePacer pacer;
    StepInput stepInput(GameInput::Direct());
    if (!playtest) GameInput::SetSource(&stepInput);
    Uint64 lastFrame = SDL_GetPerformanceCounter();
    FrameTimes frameTimes;   // --perf: real time per frame, though the game's own frame time is fixed
    const double ticksPerMs = static_cast<double>(SDL_GetPerformanceFrequency()) / 1000.0;
    Uint64 frameStart = SDL_GetPerformanceCounter();
    bool handedOver = false;   // the script ended with `play`
    while (!context->GetExit()) {
        const Uint64 thisFrame = SDL_GetPerformanceCounter();
        const double elapsedMs = static_cast<double>(thisFrame - lastFrame) / ticksPerMs;
        lastFrame = thisFrame;
        if (!scriptHasIt && Util::Input::IsKeyDown(Util::Keycode::F11)) {   // the player's own key, not the game's
            DisplaySettings display = GameSettings::Display();
            display.fullscreen = !display.fullscreen;
            GameSettings::SetDisplay(display);
            GameSettings::Save();
        }
        int drawableWidth = 0, drawableHeight = 0;
        window.KeepOffExclusive();
        window.DrawableSize(drawableWidth, drawableHeight);
        screen.Begin(drawableWidth, drawableHeight);
        if (lastFrameStart != 0) {
            devStats.frames.Add(static_cast<float>(static_cast<double>(thisFrame - lastFrameStart) / devTicksPerMs));
            devStats.work.Add(lastWork);
            ++devStats.frame;
        }
        lastFrameStart = thisFrame;
        switch (app.GetCurrentState()) {
            case App::State::START:
                app.Start();
                SDL_SetWindowTitle(SDL_GL_GetCurrentWindow(), app.Title().c_str());
                pacer.Reset();   // the time Start took isn't the game's
                lastFrame = SDL_GetPerformanceCounter();
                break;

            case App::State::UPDATE:
            case App::State::DIALOGUE:
            case App::State::START_MENU:
            case App::State::INVENTORY_MENU:
            case App::State::SHOP:
            case App::State::SETTINGS:
            case App::State::SCREEN:
            case App::State::TITLE:
                if (scriptHasIt) {
                    app.Update();   // exactly one step and one picture a frame
                } else {
                    stepInput.BeginFrame();
                    bool draw = true;
                    for (int i = pacer.StepsFor(elapsedMs); i > 0; --i) {
                        draw = app.Step();
                        stepInput.EndStep();
                        if (!draw || app.GetCurrentState() == App::State::END) break;
                    }
                    if (draw) app.Draw();
                }
                break;

            case App::State::END:
                app.End();
                context->SetExit(true);
                break;
        }
        gradePass.Apply(virtualWidth, virtualHeight);   // in the virtual screen
        // After drawing, before the frame is shown: the script checks this
        // frame and picks the next frame's keys.
        if (playtest && !handedOver && !context->GetExit()) {
            playtest->EndFrame(app.GetPlaytestHost());
            if (playtest->HandedOver()) {
                // `play`: from the next frame on it is an ordinary game. Saves
                // stay in <out>/user, so the player's own are never touched.
                handedOver = true;
                scriptHasIt = false;
                overlay.HandedOver(debugBuild);
                WriteReport(*playtest, out, scriptPath, perf ? frameTimes.Line() : "");
                GameInput::SetSource(&stepInput);
                pacer.Reset();
                GameSettings::SetVolume(GameSettings::DEFAULT_VOLUME);
                GameSettings::Load();   // the run's own settings.json, if the player changed it
                window.Apply(GameSettings::Display());   // vsync on unless that says otherwise
                window.RestoredSize(startWidth, startHeight);
                SDL_ShowWindow(SDL_GL_GetCurrentWindow());
                SDL_RaiseWindow(SDL_GL_GetCurrentWindow());
            } else if (playtest->Finished()) {
                context->SetExit(true);
            }
        }
        // The picture into the window, scaled.
        screen.Present(drawableWidth, drawableHeight, GameSettings::Display().scale);
        // ---- The developer overlay: after the script's checks and dumps, the grade and
        // the scaling, before the frame is shown: on the screen, at the window's own
        // size, but never in a dump.
        if (!context->GetExit() || (playtest && playtest->Finished())) {
            lastWork = static_cast<float>(static_cast<double>(SDL_GetPerformanceCounter() - thisFrame) / devTicksPerMs);
            DevContext dev{app.Game(), app.GetRules(), app.GetPlaytestHost(), devStats};
            overlay.Frame(dev);
            if (!overlayShot.empty() && playtest && playtest->Finished()) {
                int missing = 0;
                const bool saved = app.GetPlaytestHost().SaveScreenshot(overlayShot, missing);
                std::cout << (saved ? "overlay shot: " : "could not write the overlay shot ") << overlayShot << std::endl;
            }
        }
        // ----
        if (scriptHasIt) NextFrameAtOnce();
        else NextFrame(!window.VsyncActive(), thisFrame);
        if (perf) {
            const Uint64 now = SDL_GetPerformanceCounter();
            frameTimes.Add(static_cast<float>(static_cast<double>(now - frameStart) / ticksPerMs));
            frameStart = now;
        }
    }

    // A size the player gave the window by hand is kept for next time.
    int endWidth = 0, endHeight = 0;
    if (!scriptHasIt && !windowSize && window.RestoredSize(endWidth, endHeight) &&
        (endWidth != startWidth || endHeight != startHeight)) {
        DisplaySettings display = GameSettings::Display();
        display.width = endWidth;
        display.height = endHeight;
        GameSettings::SetDisplay(display);
        GameSettings::Save();
    }
    GameSettings::SetDisplayHook(nullptr);
    if (!playtest) {
        GameInput::SetSource(nullptr);
        return 0;
    }
    GameInput::SetSource(nullptr);
    if (handedOver) return playtest->Failures() == 0 ? 0 : 1;   // its report is written
    WriteReport(*playtest, out, scriptPath, perf ? frameTimes.Line() : "");
    if (!playtest->Finished()) {   // the window was closed
        std::cout << "STOPPED before the script ended" << std::endl;
        return 1;
    }
    return playtest->Failures() == 0 ? 0 : 1;
}
