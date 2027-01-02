#include "FriendlyErrors.hpp"

#include "MapCatalog.hpp"
#include "MapEditor.hpp"

#include <cctype>
#include <functional>
#include <regex>
#include <utility>
#include <vector>

namespace FriendlyErrors {
namespace {

// One part of a place: "then[0]" is {then, 0}; "looks[1].if" is {looks, 1}, {if, -1}.
struct Part {
    std::string name;
    int index = -1;
};

std::vector<Part> Parts(const std::string& segment) {
    std::vector<Part> parts;
    static const std::regex PART(R"(([A-Za-z_][A-Za-z0-9_]*)(\[(\d+)\])?)");
    for (auto it = std::sregex_iterator(segment.begin(), segment.end(), PART); it != std::sregex_iterator(); ++it)
        parts.push_back({(*it)[1].str(), (*it)[3].matched ? std::stoi((*it)[3].str()) : -1});
    return parts;
}

std::string Number(int index) { return std::to_string(index + 1); }

// "give_item": "give item"
std::string KindWords(const std::string& kind) {
    std::string words = kind;
    for (char& c : words)
        if (c == '_') c = ' ';
    return words;
}

bool IsConditionList(const std::string& name) {
    return name == "visibleIf" || name == "if" || name == "all" || name == "any" || name == "not";
}

// The parts of a place in words. `owner`: "npc", "trigger" or "" (a file's own list).
std::string Place(const std::string& owner, const std::vector<std::string>& segments) {
    std::vector<std::string> said;
    std::string last;   // the name of the part before: what kind of list we are in
    for (size_t s = 0; s < segments.size(); ++s) {
        const std::vector<Part> parts = Parts(segments[s]);
        for (size_t p = 0; p < parts.size(); ++p) {
            const Part& part = parts[p];
            const bool top = s == 0 && p == 0;
            const std::string n = part.index >= 0 ? Number(part.index) : "";
            if (top && owner == "npc" && part.name == "then")
                said.push_back(n.empty() ? "what happens after talking" : "after talking, step " + n);
            else if (top && owner == "npc" && part.name == "visibleIf")
                said.push_back(n.empty() ? "when they are there" : "when they are there, condition " + n);
            else if (top && owner == "npc" && part.name == "dialogue")
                said.push_back(n.empty() ? "what they say" : "what they say, entry " + n);
            else if (top && owner == "npc" && part.name == "looks")
                said.push_back(n.empty() ? "how they look" : "look " + n);
            else if (top && owner == "trigger" && part.name == "then")
                said.push_back(n.empty() ? "what it does" : "what it does, step " + n);
            else if (top && owner == "trigger" && part.name == "if")
                said.push_back(n.empty() ? "when it may happen" : "when it may happen, condition " + n);
            else if (part.name == "if")
                said.push_back(n.empty() ? "its condition" : "its condition " + n);
            else if (part.name == "then")
                said.push_back(n.empty() ? "what it does then" : "its step " + n);
            else if (part.name == "else")
                said.push_back(n.empty() ? "what it does otherwise" : "its step " + n + " otherwise");
            else if (part.name == "all")
                said.push_back(n.empty() ? "\"all of\"" : "\"all of\", condition " + n);
            else if (part.name == "any")
                said.push_back(n.empty() ? "\"one of\"" : "\"one of\", condition " + n);
            else if (part.name == "not")
                said.push_back("\"not\"");
            else if (part.name == "start_dialogue" && last == "dialogue")
                continue;   // "dialogue": "id" is checked as this effect
            else if (part.index < 0 && s + 1 == segments.size() && p + 1 == parts.size())   // the kind checked
                said.push_back((IsConditionList(last) ? "the condition \"" : "\"") + KindWords(part.name) + "\"");
            else
                said.push_back(KindWords(part.name) + (n.empty() ? "" : " " + n));
            last = part.name;
        }
    }
    std::string out;
    for (const auto& w : said) out += (out.empty() ? "" : ", ") + w;
    return out;
}

std::string ThingWord(const std::string& thing) {
    if (thing == "dialogue") return "conversation";
    if (thing == "npc" || thing == "NPC") return "person";
    return thing;
}

// What the field an old file used is now called, in words.
std::string FieldWords(const std::string& field) {
    if (field == "then") return "what happens after talking";
    if (field == "visibleIf") return "when they are there";
    if (field == "then (an \"if\")") return "what happens after talking, with a condition";
    return field;
}

// The problem in words; as written if it isn't one of these.
struct Pattern {
    std::regex re;
    std::function<std::string(const std::smatch&)> say;
};

const std::vector<Pattern>& Problems() {
    using M = const std::smatch&;
    static const std::vector<Pattern> patterns = [] {
        std::vector<std::pair<const char*, std::function<std::string(M)>>> table = {
            {R"re(unknown item "([^"]*)".*)re",
             [](M m) { return "there is no item called \"" + m[1].str() + "\": add it to the items first, or choose one that is there"; }},
            {R"re(no (\w+) "([^"]*)"( in .*)?)re",
             [](M m) { return "there is no " + ThingWord(m[1].str()) + " called \"" + m[2].str() + "\""; }},
            {R"re(no (\w+) "([^"]*)" \((.*)\))re",
             [](M m) { return "there is no " + ThingWord(m[1].str()) + " called \"" + m[2].str() + "\" (there are: " + m[3].str() + ")"; }},
            {R"re(unknown condition "([^"]*)")re", [](M m) { return "\"" + m[1].str() + "\" isn't a condition the game knows"; }},
            {R"re(unknown effect "([^"]*)")re", [](M m) { return "\"" + m[1].str() + "\" isn't something the game can do"; }},
            {R"re(expected a name, got .*)re", [](M) { return std::string("it needs a name"); }},
            {R"re(expected a name or a list of names, got .*)re", [](M) { return std::string("it needs a name, or several"); }},
            {R"re(expected a line or a list of lines)re", [](M) { return std::string("it needs a line to say, or several"); }},
            {R"re(expected "MAP X Y", got .*)re",
             [](M) { return std::string("it needs a map and a cell to go to, such as \"Office 3 4\""); }},
            {R"re(expected a list of \{"itemName".*)re",
             [](M) { return std::string("it needs the things to sell, each with how many there are"); }},
            {R"re(expected an item name or \{"item".*)re",
             [](M) { return std::string("it needs an item, and how many if more than one"); }},
            {R"re(expected a list of conditions)re", [](M) { return std::string("it needs a list of conditions"); }},
            {R"re(expected a (condition|effect) like .*)re",
             [](M m) {
                 return std::string(m[1].str() == "condition" ? "this isn't written as a condition: each one says what it checks"
                                                              : "this isn't written as something to do: each step says what it does");
             }},
            {R"re(expected the id of a (\w+) in .*, got .*)re", [](M m) { return "it needs a " + ThingWord(m[1].str()); }},
            {R"re(expected a list of \{"if": \[\.\.\.\], "texture".*)re",
             [](M) { return std::string("the looks must be a list: each one a picture, and when it is worn"); }},
            {R"re(expected \{"if": \[\.\.\.\], "texture".*)re", [](M) { return std::string("this look needs a picture"); }},
            {R"re(expected a list of \{"if": \[\.\.\.\], "lines".*)re",
             [](M) { return std::string("what they say must be lines to say, or a conversation"); }},
            {R"re(expected \{"if": \[\.\.\.\], "lines".*)re", [](M) { return std::string("this entry needs lines to say"); }},
            {R"re(expected (.*), got .*)re", [](M m) { return "it needs " + m[1].str(); }},
            {R"re(unexpected "([^"]*)" in an if \(if, then, else\))re",
             [](M m) {
                 return "a step with a condition has only the condition and what to do (and what to do otherwise); \"" +
                        m[1].str() + "\" doesn't belong there";
             }},
            {R"re(an if needs "then" or "else")re",
             [](M) { return std::string("a step with a condition needs something to do when it holds, or when it doesn't"); }},
            {R"re("([^"]*)" was replaced by (.*))re",
             [](M m) {
                 return "it is written the old way (\"" + m[1].str() + "\"), which the game doesn't read any more: set " +
                        FieldWords(m[2].str()) + " again";
             }},
            {R"re(missing the top-level "(\w+)" array)re",
             [](M m) { return "the file has no list of " + (m[1].str() == "npcs" ? std::string("people") : m[1].str()) + " in it"; }},
            {R"re(lines must be strings, got .*)re", [](M) { return std::string("one of its lines isn't text"); }},
            {R"re(unexpected "([^"]*)" \(if, lines\))re",
             [](M m) { return "it has \"" + m[1].str() + "\", which the game doesn't read here (only the condition and the lines)"; }},
            {R"re(the id is used twice)re", [](M) { return std::string("another trigger has the same name"); }},
            {R"re(needs "on": an event type)re", [](M) { return std::string("it doesn't say what it waits for"); }},
            {R"re(unknown event "([^"]*)" \((.*)\))re",
             [](M m) { return "it waits for \"" + m[1].str() + "\", which never happens in the game (these do: " + m[2].str() + ")"; }},
            {R"re(needs "then": the effects)re", [](M) { return std::string("it doesn't say what it does"); }},
        };
        std::vector<Pattern> out;
        for (auto& [re, say] : table) out.push_back({std::regex(re), std::move(say)});
        return out;
    }();
    return patterns;
}

std::string Problem(const std::string& problem) {
    std::smatch m;
    for (const Pattern& p : Problems())
        if (std::regex_match(problem, m, p.re)) return p.say(m);
    return problem;
}

std::string ZoneProblem(const std::string& problem) {
    static const std::regex NO_MAP_BUT(R"re(there is no map "([^"]*)"; did you mean "([^"]*)"\?)re");
    static const std::regex NO_MAP(R"re(there is no map "([^"]*)")re");
    static const std::regex OUTSIDE(R"re(reaches outside (\S+) \(.*\))re");
    std::smatch m;
    if (std::regex_match(problem, m, NO_MAP_BUT))
        return "is on a map called \"" + m[1].str() + "\", but there is no such map; did you mean \"" + m[2].str() + "\"?";
    if (std::regex_match(problem, m, NO_MAP))
        return "is on a map called \"" + m[1].str() + "\", but there is no such map";
    if (std::regex_match(problem, m, OUTSIDE))
        return "goes past the edge of " + m[1].str() + ": make it smaller, or move it onto the map";
    if (problem == "the player can't walk on any of it")
        return "can never be entered: the player can't stand on any of its cells";
    return problem;
}

std::string Capitalised(std::string s) {
    if (!s.empty()) s[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(s[0])));
    return s;
}

// A thing the map names as "prop 88" or "NPC 103 \"Chief\"": what the palette calls it.
std::string Thing(const std::string& kind, const std::string& id, const Words& words) {
    std::string name = words.thing ? words.thing(kind, std::stoi(id)) : "";
    if (name.empty()) name = kind == "NPC" ? "person" : kind;
    if (kind == "NPC" && words.person) {
        if (const std::string person = words.person(std::stoi(id)); !person.empty()) return person;
    }
    return "the " + name;
}

// The map's warnings (DepthOrder, MapChecks, the culling margin), or "" if it is none of them.
std::string MapProblem(const std::string& message, const Words& words) {
    static const std::string THING = R"re((tile|prop|NPC|item) (-?\d+) \(x (\d+), y (\d+)\))re";
    static const std::regex DEPTH_CAMERA("draw order of " + THING + " and " + THING + " depends on where the camera is.*");
    static const std::regex DEPTH_EQUAL("draw order of " + THING + " and " + THING + ": equal z .*");
    static const std::regex DOOR(R"re(door \(990\) at (\S+) \(x (\d+), y (\d+)\).*: no warp starts next to it, so it does nothing)re");
    static const std::regex MUSIC(R"re(no music for (\S+): walking in from (\S+) changes the music to DEFAULT)re");
    static const std::regex TOO_BIG(R"re(prop (\d+) \(.*\): .* world units from its centre to its edge, .*; it pops in at the screen edge)re");
    static const std::string CUT_OFF = R"re(.*: the player can't get to it from where they enter(?:; the (triggers? .*))?)re";
    static const std::regex AWAY(R"re((?:(NPC|item|prop) (\d+)(?: .*)?|the cell) at (\S+) \(x (-?\d+), y (-?\d+)\))re" + CUT_OFF);
    static const std::regex WAITS_OUTSIDE(R"re(trigger "([^"]*)": (-?\d+) (-?\d+) is outside (\S+), which is .*)re");
    static const std::regex ZONE_AWAY(R"re(zone "([^"]*)" at (\S+) \(x )re" + CUT_OFF);
    static const std::regex WARP_AWAY(R"re((.+) (-?\d+) (-?\d+) -> (.+) -?\d+ -?\d+: the player can't walk to .* from where they enter, (and|but) .*)re");
    static const std::regex NO_WAY_BACK(R"re(.*there is no way back: no warps lead from (\S+) to (\S+))re");
    static const std::regex BLIND(
        R"re(NPC (\d+) ".*": looks (\w+) (at a wall|off the map|at NPC (\d+) ".*"), so they never see the player)re");
    std::smatch m;
    auto at = [](const std::string& x, const std::string& y) { return " at " + x + "," + y; };
    if (std::regex_match(message, m, BLIND)) {
        std::string way = m[2].str();
        for (char& c : way) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        const std::string at = m[4].matched ? "straight at " + Thing("NPC", m[4], words) + ", who always stands there"
                               : m[3] == "off the map" ? "off the edge of the map"
                                                       : "straight into a wall";
        return Capitalised(Thing("NPC", m[1], words)) + " is looking " + way + ", " + at +
               ", so they never see the player. Turn them towards open floor";
    }
    if (std::regex_match(message, m, DEPTH_CAMERA))
        return Capitalised(Thing(m[1], m[2], words)) + at(m[3], m[4]) + " and " + Thing(m[5], m[6], words) + at(m[7], m[8]) +
               " overlap: which one is drawn on top changes as the camera moves. Move one of them a little apart";
    if (std::regex_match(message, m, DEPTH_EQUAL))
        return Capitalised(Thing(m[1], m[2], words)) + at(m[3], m[4]) + " and " + Thing(m[5], m[6], words) + at(m[7], m[8]) +
               " overlap at the same depth: the game may draw either one on top";
    if (std::regex_match(message, m, DOOR))
        return "The door" + at(m[2], m[3]) + " on " + m[1].str() +
               " leads nowhere: no warp starts next to it. Join it to a map with the Warp tool, or take it away";
    if (std::regex_match(message, m, MUSIC))
        return m[1].str() + " has no music of its own: walking in from " + m[2].str() + ", the default music plays";
    if (std::regex_match(message, m, TOO_BIG))
        return Capitalised(Thing("prop", m[1], words)) + " is so big that it can pop into view at the edge of the screen";
    auto cutOff = [](const std::string& map, const std::ssub_match& triggers) {
        return " on " + map + " can't be reached: the player can't get there from where they come in" +
               (triggers.matched ? ". The " + triggers.str() : "");
    };
    if (std::regex_match(message, m, AWAY))
        return (m[1].matched ? Capitalised(Thing(m[1], m[2], words)) : "The cell") + at(m[4], m[5]) + cutOff(m[3], m[6]);
    if (std::regex_match(message, m, WAITS_OUTSIDE))
        return "The trigger \"" + m[1].str() + "\" waits" + at(m[2], m[3]) + ", which is past the edge of " + m[4].str();
    if (std::regex_match(message, m, ZONE_AWAY)) return "The zone \"" + m[1].str() + "\"" + cutOff(m[2], m[3]);
    if (std::regex_match(message, m, WARP_AWAY))
        return "The way from " + m[1].str() + " to " + m[4].str() + at(m[2], m[3]) +
               " can't be reached: the player can't walk there from where they come in" +
               (m[5].str() == "and" ? ", and nothing else leads where it goes" : ". " + m[4].str() + " can be reached another way");
    if (std::regex_match(message, m, NO_WAY_BACK))
        return "There is no way back from " + m[1].str() + " to " + m[2].str() + ": no warp in " + m[1].str() + " leads back";
    return "";
}

// A way from one map to another that can't work (MapChecks::WarpErrors); "" if it is something else.
std::string WarpProblem(const std::string& message) {
    static const std::regex WARP(R"re((.+) (-?\d+) (-?\d+) -> (.+) (-?\d+) (-?\d+): (.*))re");
    static const std::regex NO_MAP(R"re(there is no map "([^"]*)"(?:; did you mean "([^"]*)"\?)?)re");
    static const std::regex OUTSIDE(R"re((-?\d+) (-?\d+) is outside (.+), which is .*)re");
    static const std::regex ON_DOOR(R"re(.* is the door \(990\) itself; .*)re");
    static const std::regex SOLID(R"re(.* is not walkable \(.*\), so the warp can never trigger)re");
    static const std::regex NO_DOOR(R"re(.* has no door \(990\) next to it, so the warp can never trigger)re");
    static const std::regex LANDS(R"re(it lands on a cell that is not walkable \(.*\))re");
    static const std::regex UNUSED(R"re(never used, because line \d+ starts from the same cell and replaces it)re");
    if (message == "missing, so no door leads anywhere") return "No door leads anywhere: the game's file connections.txt is missing. Put a file of that name in its maps folder (an empty one will do), then join the maps with the Warp tool";
    if (message == "expected \"src x y -> dst x y\"") return "A line of the game's file connections.txt can't be read, so the way between two maps it stood for is gone";
    std::smatch w, m;
    if (!std::regex_match(message, w, WARP)) return "";
    const std::string why = w[7].str(), from = w[2].str() + "," + w[3].str() + " on " + w[1].str(), to = w[5].str() + "," + w[6].str() + " on " + w[4].str();
    const std::string way = "The way from " + w[1].str() + " to " + w[4].str(), again = ". Take it away with Remove in the Warp tool's list, then join the two maps again";
    if (std::regex_match(why, m, NO_MAP))
        return way + " leads nowhere: there is no map called \"" + m[1].str() + "\"" +
               (m[2].matched ? ". Did you mean \"" + m[2].str() + "\"?" : ".") + " Take it away with Remove in the Warp tool's list";
    if (std::regex_match(why, m, OUTSIDE)) return way + " can't be used: " + m[1].str() + "," + m[2].str() + " is past the edge of " + m[3].str() + again;
    if (std::regex_match(why, ON_DOOR)) return way + " can't be used: it starts on the door itself, not in front of it" + again;
    if (std::regex_match(why, SOLID)) return way + " can't be used: nobody can stand at " + from + again;
    if (std::regex_match(why, NO_DOOR)) return way + " can't be used: there is no door next to " + from + again;
    if (std::regex_match(why, UNUSED))
        return way + " is never used: another one starts from the same place, " + from + ". Take one of them away with Remove in the Warp tool's list";
    if (std::regex_match(why, LANDS)) return way + " ends where nobody can stand, at " + to + again;
    return "";
}

// game.json's problems, and a new game that can't start (MapChecks::StartErrors); "" if it is neither.
std::string GameProblem(const std::string& message, const Words& words) {
    static const std::regex START(R"re((?:.*: )?a new game can't start: (.*))re");
    static const std::regex NO_MAP(R"re(there is no map "([^"]*)"(?:; did you mean "([^"]*)"\?)?)re");
    static const std::regex OUTSIDE(R"re((-?\d+) (-?\d+) is outside (.+), which is .*)re");
    static const std::regex STAND(R"re(nobody can stand at (.+) \(x (\d+), y (\d+)\).*?\((?:(prop|NPC|item) (\d+))?.*\))re");
    static const std::regex FIELD(R"re(game\.json: (title|saves|start|bag|money)\b.*)re");
    static const std::string MEND = " Right-click a cell and choose \"The game starts here\"";
    std::smatch m;
    if (std::regex_match(message, m, START)) {
        const std::string why = m[1].str();
        std::string said = why + ".";
        if (std::regex_match(why, m, NO_MAP))
            said = "there is no map called \"" + m[1].str() + "\"" + (m[2].matched ? "; did you mean \"" + m[2].str() + "\"?" : ".");
        else if (std::regex_match(why, m, OUTSIDE))
            said = m[1].str() + "," + m[2].str() + " is past the edge of " + m[3].str() + ".";
        else if (std::regex_match(why, m, STAND))
            said = "nobody can stand at " + m[2].str() + "," + m[3].str() + " on " + m[1].str() + ", " +
                   (m[4].matched ? Thing(m[4], m[5], words) + " is in the way." : "there is no floor to walk on.");
        return "A new game can't start: " + said + MEND;
    }
    if (std::regex_match(message, m, FIELD)) {
        const std::string field = m[1].str();
        if (field == "title") return "The game has no title. Give it one with Game > Title and menu";
        if (field == "start") return "The game doesn't say well where a new game starts." + MEND;
        if (field == "saves")
            return "The name of the folder for the game's saves is missing or can't be used. RPGEngine Studio's first page can mend it";
        return "Whether the start menu shows " + (field == "bag" ? std::string("a bag") : field) +
               " isn't said well. Choose it with Game > Title and menu";
    }
    if (message.rfind("game.json: ", 0) == 0)
        return "The game's title and start can't be read, and nothing here changes them until they can. RPGEngine Studio's first page "
               "can mend them";
    return "";
}

// The game's own files (CheckScreenPictures, CheckMusic), or "" if it is neither.
std::string FileProblem(const std::string& message) {
    static const std::regex PICTURE(R"re((UI|player)/([^:]+): ([^]*))re");
    static const std::regex MUSIC(R"re(bgm_mapping\.json: (.*): there is no music file "([^"]*)")re");
    static const std::regex NO_DEFAULT(R"re(bgm_mapping\.json: no "DEFAULT", so (.*) would play .*)re");
    std::smatch m;
    const auto maps = [](std::string names) {   // "DEFAULT" plays wherever nothing else is chosen
        static const std::regex DEFAULT(R"((^|, )DEFAULT(?=, |$))");
        return std::regex_replace(names, DEFAULT, "$1every map without music of its own");
    };
    if (std::regex_match(message, m, PICTURE)) {
        const std::string why = m[3].str(), folder = m[1].str();
        const std::string wrong = why.rfind("not there", 0) == 0    ? "is missing from the game's " + folder + " folder"
                                  : why.rfind("can't load", 0) == 0 ? "can't be opened: the file is damaged, or isn't a picture"
                                                                    : "is saved in a way the game can't draw";
        return "The picture " + m[2].str() + ", which the game draws " + (folder == "UI" ? "its screens" : "the player") + " with, " + wrong +
               ". Take it from a new game, or save another one by that name";
    }
    if (std::regex_match(message, m, MUSIC)) {
        const std::string file = m[2].str();
        return "The music " + file.substr(file.find_last_of('/') + 1) + " isn't there. It should play on " + maps(m[1].str()) +
               ": put the file back, or choose other music";
    }
    if (std::regex_match(message, m, NO_DEFAULT)) return "No music is chosen for " + m[1].str() + ", nor for maps without music of their own";
    return "";
}

}  // namespace

Words WordsOf(const MapCatalog& catalog) {
    Words words;
    words.person = [&catalog](int id) {
        const CatalogEntry* e = catalog.Find(id, false);
        return e && e->kind == EntryKind::NPC && !e->name.empty() ? e->name : std::string();
    };
    words.thing = [&catalog](const std::string& kind, int id) {
        const CatalogEntry* e = catalog.Find(id, kind == "tile");
        if (!e) return std::string();
        std::string name = MapEditor::DisplayName(*e);
        for (char& c : name) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return name;
    };
    return words;
}

namespace {

// An ending of story.json (ContentTools::CheckStoryOutline), or "" if it isn't about one.
std::string EndingProblem(const std::string& message) {
    static const std::regex ENDING(R"re(story\.json: ending "([^"]*)": (.*))re");
    std::smatch m;
    if (!std::regex_match(message, m, ENDING)) return "";
    const std::string ending = "The ending \"" + m[1].str() + "\" ", why = m[2].str();
    const auto starts = [&](const char* text) { return why.rfind(text, 0) == 0; };
    if (starts("nothing leads to it")) return ending + "never happens: nothing leads to it yet. Choose when it happens in Endings";
    if (starts("can never be shown"))
        return ending + "can never happen: the player can't get to what leads to it, or what it asks for never holds";
    if (starts("may have only its title"))
        return ending + "may have only its title to show: give a page words for \"otherwise\", or one that is always shown";
    static const std::regex UNWRITTEN("page ([0-9]+) has no words yet");
    if (std::regex_match(why, m, UNWRITTEN)) return ending + "has nothing on page " + m[1].str() + " yet: write what the player reads there";
    if (starts("never comes from"))
        return ending + "never comes from one of its places: " +
               (why.find(": their conversation always takes") != std::string::npos ? "the conversation there always takes the player to another map first"
                                                                                   : "another ending always ends the game first there") +
               ". Look at \"Where it happens\" in Endings";
    if (starts("has only its title")) return ending + "has only its title to show: write a page for it";
    return "";
}

}  // namespace

std::string Plain(const std::string& message, const Words& words) {
    static const std::regex FILE(R"(^([A-Za-z0-9_]+\.(json|csv|txt))(:\d+)?: )");
    static const std::regex ZONE(R"re(^zone "([^"]*)": )re");
    static const std::regex NPC(R"(^NPC (-?\d+): )");
    static const std::regex TRIGGER(R"re(^trigger "([^"]*)": )re");
    static const std::regex TRIGGER_AT(R"(^triggers\[(\d+)\]: )");
    static const std::regex SEGMENT(R"(^([A-Za-z_][A-Za-z0-9_]*(\[\d+\])?(\.[A-Za-z_]+(\[\d+\])?)*): )");
    if (const std::string file = FileProblem(message); !file.empty()) return file;
    if (const std::string ending = EndingProblem(message); !ending.empty()) return ending;
    std::string rest = message;
    std::smatch m;
    if (const std::string game = GameProblem(message, words); !game.empty()) return game;
    if (std::regex_search(rest, m, FILE)) rest = m.suffix().str();
    if (std::regex_search(rest, m, ZONE)) return "The zone \"" + m[1].str() + "\" " + ZoneProblem(m.suffix().str());
    if (const std::string map = MapProblem(rest, words); !map.empty()) return map;
    if (const std::string warp = WarpProblem(rest); !warp.empty()) return warp;

    std::string owner, who;
    if (std::regex_search(rest, m, NPC)) {
        const int id = std::stoi(m[1].str());
        const std::string name = words.person ? words.person(id) : "";
        owner = "npc";
        who = name.empty() ? "person " + m[1].str() : name;
        rest = m.suffix().str();
    } else if (std::regex_search(rest, m, TRIGGER)) {
        owner = "trigger";
        who = "the trigger \"" + m[1].str() + "\"";
        rest = m.suffix().str();
    } else if (std::regex_search(rest, m, TRIGGER_AT)) {
        owner = "trigger";
        who = "trigger " + Number(std::stoi(m[1].str()));
        rest = m.suffix().str();
    }
    std::vector<std::string> segments;
    while (std::regex_search(rest, m, SEGMENT)) {
        segments.push_back(m[1].str());
        rest = m.suffix().str();
    }
    const std::string problem = Problem(rest);
    if (owner.empty() && segments.empty() && problem == rest) return message;   // nothing it knows
    std::string place = who;
    if (const std::string parts = Place(owner, segments); !parts.empty()) place += (place.empty() ? "" : ": ") + parts;
    if (place.empty()) return Capitalised(problem);
    return Capitalised(place) + ": " + problem;
}

std::string PlainNames(const std::string& names, const Words& words) {
    static const std::regex FILE(R"re( in (?:[a-z_]+\.(?:json|txt)|the data files))re"), NPC(R"re(NPC (\d+))re");
    std::string rest = std::regex_replace(names, FILE, ""), out;
    for (std::smatch m; std::regex_search(rest, m, NPC); rest = m.suffix().str()) {
        const std::string name = words.person ? words.person(std::stoi(m[1].str())) : "";
        out += m.prefix().str() + (name.empty() ? "person " + m[1].str() : name);
    }
    return out + rest;
}

}  // namespace FriendlyErrors
