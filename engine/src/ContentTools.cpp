#include "ContentTools.hpp"

#include "Character.hpp"
#include "ColorGrade.hpp"
#include "EndingEditor.hpp"
#include "Endings.hpp"
#include "Lighting.hpp"
#include "FallbackImages.hpp"
#include "Fields.hpp"
#include "GameConfig.hpp"
#include "GameFile.hpp"
#include "ItemDatabase.hpp"
#include "MapCatalog.hpp"
#include "MapChecks.hpp"
#include "MapGrid.hpp"
#include "MapPreview.hpp"
#include "NpcRules.hpp"
#include "PngIO.hpp"
#include "ResourcePaths.hpp"
#include "Triggers.hpp"
#include "Zones.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <map>
#include <regex>
#include <set>
#include <sstream>

namespace fs = std::filesystem;
using json = nlohmann::json;

namespace ContentTools {

std::vector<std::string> MapNames(const std::string& root) {
    std::vector<std::string> names;
    std::error_code ec;
    for (const auto& entry : fs::directory_iterator(fs::u8path(root + "/maps"), ec)) {
        const std::string file = entry.path().filename().u8string();
        const std::string suffix = "_ground.csv";
        if (file.size() > suffix.size() && file.compare(file.size() - suffix.size(), suffix.size(), suffix) == 0)
            names.push_back(file.substr(0, file.size() - suffix.size()));
    }
    std::sort(names.begin(), names.end());
    return names;
}

std::vector<std::string> MapNames() { return MapNames(ResourcePaths::Root()); }

std::vector<Warp> ReadWarps(const std::string& root, std::vector<std::string>* errors) {
    std::vector<Warp> warps;
    std::ifstream file(fs::u8path(root + "/maps/connections.txt"));
    std::string line;
    for (int n = 1; std::getline(file, line); ++n) {
        if (const auto c = line.find("//"); c != std::string::npos) line.erase(c);
        std::istringstream in(line);
        Warp w{n, "", 0, 0, "", 0, 0};
        std::string arrow;
        if (!(in >> w.from)) continue;   // blank line
        w.fromCol = static_cast<int>(line.find(w.from)) + 1;
        in >> w.fx >> w.fy >> arrow >> std::ws;
        if (in) w.toCol = static_cast<int>(in.tellg()) + 1;
        if (!(in >> w.to >> w.tx >> w.ty) || arrow != "->") {
            if (errors) errors->push_back("connections.txt:" + std::to_string(n) + ": expected \"src x y -> dst x y\"");
            continue;
        }
        warps.push_back(w);
    }
    return warps;
}

std::vector<Warp> ReadWarps(std::vector<std::string>* errors) { return ReadWarps(ResourcePaths::Root(), errors); }

namespace {

// A data file as JSON; a problem goes to `errors` and gives a discarded value (not null, which the
// file itself may hold).
json LoadJson(const std::string& relative, std::vector<std::string>* errors) {
    std::ifstream file(fs::u8path(ResourcePath("/" + relative)));
    if (!file.is_open()) {
        if (errors) errors->push_back(relative + ": missing");
        return json::value_t::discarded;
    }
    try {
        return json::parse(file);
    } catch (const json::exception& e) {
        if (errors) errors->push_back(relative + ": not valid JSON: " + e.what());
        return json::value_t::discarded;
    }
}

// The array at file[key] (a copy, so it can come from a temporary file).
json List(const json& file, const char* key) {
    return file.is_object() && file.contains(key) && file[key].is_array() ? file[key] : json::array();
}

MapLayer Layer(const std::string& map, const char* which) {
    return MapGrid::LoadCsv(ResourcePath("/maps/" + map + "_" + which + ".csv"));
}

std::string NpcLabel(const json& npc) {
    const Fields f(npc);
    const std::string name = f.Text("name", "");
    return "NPC " + std::to_string(f.Id().value_or(0)) + (name.empty() ? "" : " " + name) + " (" + f.Text("texture", "?") + ")";
}

}  // namespace

namespace {
class NoSprites : public Character {
public:
    NoSprites() : Character(0.0f, 0.0f) {}

protected:
    void LoadSprites() override {}
};
}  // namespace

GameRuleSet::GameRuleSet(ActionScreen* screen)
    : m_Player(std::make_unique<NoSprites>()), m_Definition(MakeGame()), m_Game(std::make_unique<GameContext>(*m_Player)) {
    m_Screen.to = screen;
    SetUpGame(*m_Definition, *m_Game, m_Rules, m_Dialogues, m_Screen, m_Errors);
}
GameRuleSet::~GameRuleSet() = default;
StoryReach GameRuleSet::Reach() const { return StoryReach::Find(ResourcePaths::Root(), m_Definition->Start().map, m_Rules, PresentTopic()); }

StoryIndex GameRuleSet::Story() const {
    StoryIndex index(m_Rules, PresentTopic());
    index.Read(ResourcePaths::Root(), m_Definition.get());
    return index;
}

// ---- Checks ----

std::vector<std::string> CheckNpcs(const Rules& rules) {
    std::vector<std::string> errors;
    const json npcs = LoadJson("data/npcs.json", &errors);
    if (npcs.is_discarded()) return errors;
    return ::CheckNpcs(npcs, rules);
}

std::vector<std::string> CheckTriggers(const Rules& rules) {
    std::vector<std::string> errors;
    const json file = LoadJson("data/triggers.json", &errors);
    if (file.is_discarded()) return errors;
    Triggers triggers;
    triggers.Define(file, rules, errors);
    Zones zones;
    if (const json z = LoadJson("data/zones.json", &errors); !z.is_discarded()) zones.Define(z, errors);
    std::vector<std::string> ids;
    for (const auto& zone : zones.All()) ids.push_back(zone.id);
    for (const auto& t : triggers.All())
        if (const auto it = t.match.find("zone"); it != t.match.end() && std::find(ids.begin(), ids.end(), it->second) == ids.end()) {
            const std::string closest = ClosestName(it->second, ids);
            errors.push_back("triggers.json: trigger \"" + t.id + "\": no zone \"" + it->second + "\" in zones.json" +
                             (closest.empty() ? "" : "; did you mean \"" + closest + "\"?"));
        }
    const auto names = CheckTriggerNames(triggers.All(), rules);
    errors.insert(errors.end(), names.begin(), names.end());
    return errors;
}

std::vector<std::string> CheckTriggerNames(const std::vector<Trigger>& triggers, const Rules& rules) {
    std::vector<std::string> errors;
    const auto sources = rules.NameSources();
    for (const auto& t : triggers) {
        const EventInfo* info = rules.Event(t.on);
        for (const ArgSpec& field : info ? info->fields : std::vector<ArgSpec>{}) {
            const auto it = t.match.find(field.key);
            if (it == t.match.end() || field.type != ArgSpec::Type::NAME ||
                !std::binary_search(sources.begin(), sources.end(), field.names))
                continue;
            const auto names = rules.Names(field.names);
            if (std::binary_search(names.begin(), names.end(), it->second)) continue;
            const std::string closest = ClosestName(it->second, names);
            errors.push_back("triggers.json: trigger \"" + t.id + "\": " + field.names + " \"" + it->second + "\" doesn't exist" +
                             (closest.empty() ? "" : "; did you mean \"" + closest + "\"?"));
        }
    }
    return errors;
}

std::vector<std::string> CheckShops(const GameRuleSet& game) {
    // The game's rules, but a `shop` minds only this: the files' own checks then say where it is.
    Rules rules = game.Get();
    std::set<std::string> said;
    rules.AddEffect("shop", nullptr, [&said](const json& arg) -> std::string {
        std::set<std::string> priceless;
        std::string names;
        for (const auto& item : ReadShopItems(arg))
            if (ItemDatabase::Has(item.itemName) && ItemDatabase::GetProperties(item.itemName).buyPrice <= 0 &&
                priceless.insert(item.itemName).second)
                names += (names.empty() ? "\"" : ", \"") + item.itemName + "\"";
        if (priceless.empty()) return "";
        const bool one = priceless.size() == 1;
        return *said.insert(names + (one ? " has" : " have") + " no buyPrice above 0, so the shop doesn't offer " + (one ? "it" : "them")).first;
    });
    std::vector<std::string> found = CheckNpcs(rules);
    const std::vector<std::string> triggers = CheckTriggers(rules);
    found.insert(found.end(), triggers.begin(), triggers.end());
    DialogueLibrary dialogues = game.Dialogues();
    if (const json file = LoadJson("data/dialogues.json", nullptr); !file.is_discarded()) dialogues.Define(file, rules, found);
    // What else they find is told by the checks themselves.
    found.erase(std::remove_if(found.begin(), found.end(), [&said](const std::string& text) {
        const size_t at = text.find(": shop: ");
        return at == std::string::npos || !said.count(text.substr(at + 8));
    }), found.end());
    return found;
}

std::vector<std::string> CheckItems() {
    std::vector<std::string> errors;
    for (const auto& item : List(LoadJson("data/items.json", &errors), "items")) {
        const Fields f(item);   // the catalog names the values of the wrong type
        const std::string name = f.Text("name", ""), category = f.Text("category", "GENERAL");
        if (category != "GENERAL" && category != "KEY_ITEMS")
            errors.push_back("items.json: item \"" + (name.empty() ? "?" : name) + "\": category \"" + category +
                             "\" (GENERAL or KEY_ITEMS)");
    }
    return errors;
}

std::vector<std::string> CheckIds() {
    std::vector<std::string> errors;
    std::map<int, std::string> seen;
    const std::pair<const char*, const char*> files[] = {
        {"data/props.json", "props"}, {"data/npcs.json", "npcs"}, {"data/items.json", "items"}};
    for (const auto& [file, key] : files) {
        for (const auto& entry : List(LoadJson(file, &errors), key)) {
            const auto id = Fields(entry).Id();
            if (!id) continue;
            const auto [it, added] = seen.emplace(*id, key);
            if (!added)
                errors.push_back(std::string(file) + ": id " + std::to_string(*id) + " is also used in " +
                                 it->second + " (props, NPCs and items share one id space)");
        }
    }
    return errors;
}

std::vector<std::string> CheckMaps(const MapCatalog& catalog) {
    std::vector<std::string> errors;
    for (const auto& map : MapNames(catalog.root))
        for (const auto& d : MapPreview::ReadLayers(map, catalog).problems)
            errors.push_back(fs::u8path(d.file).filename().u8string() + ":" + std::to_string(d.line) + ": " + d.text);
    MapChecks::MapSet maps(catalog);
    std::error_code ec;
    if (const json& music = maps.Data("bgm_mapping.json"); music.is_discarded()) errors.push_back("bgm_mapping.json: not valid JSON");
    else if (fs::exists(fs::u8path(catalog.root + "/data/bgm_mapping.json"), ec)) MapChecks::ReadMusic(music, errors);
    return errors;
}

const std::vector<std::string>& ScreenPictures() {
    static const std::vector<std::string> names = {"BWTextBox3.png", "ChoiceBottom.png", "ChoiceRow.png",
                                                   "ChoiceTop.png",  "Cursor.png",       "MenuBoxUI.png",
                                                   "MenuBoxUI2.png", "PaperPage.png",    "itemstorage_bg.png"};
    return names;
}

std::vector<std::string> PlayerPictures() {
    std::vector<std::string> names;
    for (int i = 0; i < 12; ++i) names.push_back((i < 10 ? "character_00" : "character_0") + std::to_string(i) + ".png");
    for (int i = 1; i <= 12; ++i) names.push_back("run" + std::to_string(i) + ".png");
    return names;
}

std::vector<std::string> CheckScreenPictures(ImageSource& images) {
    std::vector<std::string> errors;
    const auto check = [&](const std::string& file, const char* what) {
        const LoadedImage& img = images.Load(ResourcePaths::Root() + "/" + file);
        if (img.missing) errors.push_back(file + ": not there, and the game draws " + what + " with it");
        else if (!img.problem.empty()) errors.push_back(file + ": " + img.problem);
    };
    for (const auto& name : ScreenPictures()) check("UI/" + name, "its screens");
    for (const auto& name : PlayerPictures()) check("player/" + name, "the player");
    return errors;
}

std::vector<std::string> CheckMusic(const MapCatalog& catalog) {
    std::vector<std::string> errors, ignored;   // CheckMaps names what is wrong in the file itself
    MapChecks::MapSet maps(catalog);
    const auto music = MapChecks::ReadMusic(maps.Data("bgm_mapping.json"), ignored);
    const auto there = [&](const std::string& path) {   // App::PlayBGM
        std::error_code ec;
        return fs::is_regular_file(fs::u8path(ResourcePaths::Fallback(catalog.root + path)), ec);
    };
    const auto list = [](const std::vector<std::string>& names) {
        std::string out;
        for (const auto& name : names) out += (out.empty() ? "" : ", ") + name;
        return out;
    };
    std::map<std::string, std::vector<std::string>> missing;   // file -> the maps it plays on
    for (const auto& [map, file] : music)
        if (!file.empty() && !there(file)) missing[file].push_back(map);
    for (const auto& [file, on] : missing) errors.push_back("bgm_mapping.json: " + list(on) + ": there is no music file \"" + file + "\"");
    if (music.count("DEFAULT") == 0 && !there("/audio/bgm/Route 1.mp3")) {   // App::GetMapBGM
        std::vector<std::string> without;
        for (const auto& map : maps.Names())
            if (music.count(map) == 0) without.push_back(map);
        if (!without.empty())
            errors.push_back("bgm_mapping.json: no \"DEFAULT\", so " + list(without) +
                             " would play \"/audio/bgm/Route 1.mp3\", which isn't there (\"DEFAULT\": \"\" is silence)");
    }
    return errors;
}

std::vector<std::string> CheckDisplay() {
    std::vector<std::string> errors;
    ColorGrade::Load(ResourcePath("/data/display.json"), errors);
    const Lighting lighting = Lighting::Load(ResourcePath("/data/display.json"), errors);
    const auto names = MapNames();
    for (const auto& [map, ambient] : lighting.maps)
        if (std::find(names.begin(), names.end(), map) == names.end())
            errors.push_back("display.json: lighting.maps." + map + ": there is no map \"" + map + "\"");
    return errors;
}

std::vector<std::string> CheckWarps(const MapCatalog& catalog) {
    std::vector<std::string> errors;
    const auto warps = ReadWarps(catalog.root, &errors);
    MapChecks::MapSet maps(catalog);
    std::error_code ec;
    if (!fs::exists(fs::u8path(catalog.root + "/maps/connections.txt"), ec)) {
        // A game of one map may leave it out, unless there is a door on it.
        const auto hasDoor = [&](const std::string& map) {
            for (const auto& row : maps.Get(map).props.cells)
                if (std::find(row.begin(), row.end(), GameConfig::PROP_INVISIBLE_DOOR) != row.end()) return true;
            return false;
        };
        if (maps.Names().size() > 1 || std::any_of(maps.Names().begin(), maps.Names().end(), hasDoor))
            errors.push_back("connections.txt: missing, so no door leads anywhere");
    }
    for (const auto& w : warps)
        for (const auto& e : MapChecks::WarpErrors(w, maps))
            errors.push_back("connections.txt:" + std::to_string(w.line) + ": " + e.text);
    return errors;
}

namespace {

// The data file a place is in, as people name it: "npcs.json", "maps/X_props.csv".
std::string FileOf(const StoryRef& ref, const std::string& root) {
    const auto place = ref.Resolve(root);
    if (!place) return ref.Text();
    return place->file.rfind("data/", 0) == 0 ? place->file.substr(5) : place->file;
}

// Why a situation can't be reached: the first of its `after` that can't, or its `when`.
}  // namespace

std::string WhyUnreachable(const StorySituation& s, const StoryReach& reach) {
    for (const auto& before : s.after)
        if (!reach.Got("situation", before)) return "\"" + before + "\", before it, can't be";
    return "its \"when\" can never hold";
}

StoryFindings CheckStoryOutline(const Story& story, const StoryReach& reach, const StoryIndex& index, const std::string& root) {
    StoryFindings out;
    for (const auto& s : story.Situations()) {
        if (reach.Got("situation", s.id)) continue;
        const StoryQuest* quest = story.FindQuest(s.quest);
        const bool main = quest && quest->main;
        out.problems.push_back("story.json: situation \"" + s.id + "\"" + (main ? " (main quest)" : "") + ": can never be reached: " +
                               WhyUnreachable(s, reach));
    }
    for (const auto& q : story.Quests()) {
        std::vector<std::string> ends;
        bool one = false;
        for (const auto& s : story.Situations())
            if (s.ends && s.quest == q.id) {
                ends.push_back(s.id);
                one = one || reach.Got("situation", s.id);
            }
        if (ends.empty() || one) continue;
        std::string list;
        for (const auto& e : ends) list += (list.empty() ? "" : ", ") + e;
        out.problems.push_back("story.json: quest \"" + q.id + "\": none of its ends (" + list + ") can be reached");
    }

    for (const auto& [old, name] : story.Renamed())   // a rename left half done
        if (!index.Of("flag", old).empty()) {
            const StoryIndex::Entry first = index.Of("flag", old).front();
            out.problems.push_back(FileOf(first.where, root) + ": " + first.label + " (" + first.where.Text() + "): flag \"" +
                                   old + "\" was renamed to \"" + name + "\" (story.json: flags: \"" + name + "\": was)");
        }
    for (const auto& e : story.GameEndings()) {
        const std::string where = "story.json: ending \"" + e.id + "\": ";
        std::string from;
        for (const auto& use : index.Of("ending", e.id))
            if (use.use == StoryIndex::Use::SETS) from += (from.empty() ? "" : ", ") + use.label;
        if (from.empty()) out.warnings.push_back(where + "nothing leads to it");
        else if (!reach.Got("ending", e.id)) out.problems.push_back(where + "can never be shown: nothing that leads to it can happen (" + from + ")");
        if (reach.Got("ending", e.id))
            for (const auto& place : EndingEditor::Places(root, index, e.id)) {
                if (!place.live || (place.endedBy.empty() && !place.warpedAway)) continue;
                const std::string never = where + "never comes from " + place.label + ": " +
                                          (place.warpedAway ? "their conversation always takes the player to another map first"
                                                            : "\"" + place.endedBy + "\" always ends the game before it there");
                if (out.warnings.empty() || out.warnings.back() != never) out.warnings.push_back(never);   // two steps of one person's
            }
        bool unwritten = false;
        for (size_t i = 0; i < e.pages.size(); ++i) {
            if (!e.pages[i].lines.empty() || !e.pages[i].otherwise.empty()) continue;
            unwritten = true;
            out.warnings.push_back(where + "page " + std::to_string(i + 1) + " has no words yet");
        }
        if (e.pages.empty()) out.warnings.push_back(where + "has only its title to show: no page");
        else if (!unwritten && Endings::MayBeSilent(e))
            out.warnings.push_back(where + "may have only its title to show: every page has an \"if\" that may not hold");
    }
    const auto& listed = story.Flags();
    if (listed.empty() && !story.StrictFlags()) return out;
    std::vector<std::string> names;
    for (const auto& [name, about] : listed) {
        names.push_back(name);
        const auto uses = index.Of("flag", name);
        if (uses.empty()) out.warnings.push_back("story.json: flags: \"" + name + "\" is never set or read");
        const auto asked = std::find_if(uses.begin(), uses.end(), [](const StoryIndex::Entry& u) { return u.use == StoryIndex::Use::READS; });
        if (asked != uses.end() && std::none_of(uses.begin(), uses.end(), [](const StoryIndex::Entry& u) { return u.use == StoryIndex::Use::SETS; }))
            out.warnings.push_back("story.json: flags: \"" + name + "\" is asked about but never set (" + asked->label + ")");
    }
    for (const auto& name : index.Names("flag")) {
        if (listed.count(name)) continue;
        const StoryIndex::Entry first = index.Of("flag", name).front();
        const std::string where = FileOf(first.where, root) + ": " + first.label + " (" + first.where.Text() +
                                  "): flag \"" + name + "\" is not in story.json's flags";
        const std::string typo = ClosestName(name, names, 2);
        if (story.StrictFlags())
            out.problems.push_back(where + " (strictFlags)" + (typo.empty() ? "" : "; did you mean \"" + typo + "\"?"));
        else if (!typo.empty())
            out.problems.push_back(where + "; is it a typo of \"" + typo + "\"? (If not, list it there.)");
    }
    return out;
}

std::string Finding::Text() const {
    if (file.empty()) return message;
    return file + (line != 0 ? ":" + std::to_string(line) : "") + ": " + message;
}

Finding MakeFinding(Finding::Severity severity, const std::string& text) {
    // A map's name may have a space in it ("My Room_props.csv"); no other file's has.
    static const std::regex PLACE("([^:]+_(?:props|ground)\\.csv|[^: ]+\\.(?:json|csv|txt))(?::([1-9][0-9]{0,8}))?: ");
    std::smatch place;
    if (!std::regex_search(text, place, PLACE, std::regex_constants::match_continuous)) return {severity, "", 0, text};
    return {severity, place[1], place[2].matched ? std::stoi(place[2]) : 0, place.suffix()};
}

std::vector<std::string> Texts(const std::vector<Finding>& findings) {
    std::vector<std::string> texts;
    for (const auto& f : findings) texts.push_back(f.Text());
    return texts;
}

namespace {

// Several checks read each data file. What is wrong with the whole of one is said once,
// and not that a list is missing from a file that can't be read.
class WholeFiles {
public:
    bool AlreadySaid(const Finding& f) {
        const std::string file = f.file.substr(f.file.find_last_of('/') + 1);   // npos + 1 = 0
        const auto starts = [&](const char* text) { return f.message.rfind(text, 0) == 0; };
        if (starts("missing the top-level")) return m_Unreadable.count(file) > 0 || !m_Said.insert(f.message + file).second;
        const bool unreadable = f.message == "missing" || starts("not valid JSON") || starts("[json.exception") || starts("can't open");
        return unreadable && !m_Unreadable.insert(file).second;
    }

private:
    std::set<std::string> m_Unreadable, m_Said;
};

}  // namespace

// What other checks go by comes first: the files themselves, then the rules in them and the
// maps, and at the end the story, which any of those can keep from being told.
std::vector<Finding> CheckAll(const Found& found) {
    ItemDatabase::Load(ResourcePath("/data/items.json"));
    GameRuleSet rules;
    const StoryReach reach = rules.Reach();
    const StoryFindings outline = CheckStoryOutline(rules.Outline(), reach, rules.Story(), ResourcePaths::Root());
    std::vector<Finding> all;
    WholeFiles files;
    const auto add = [&](const std::vector<std::string>& part) {   // as soon as a check is done
        for (const auto& p : part) {
            Finding f = MakeFinding(Finding::Severity::PROBLEM, p);
            if (files.AlreadySaid(f)) continue;
            all.push_back(std::move(f));
            if (found) found(all.back());
        }
    };
    const auto warn = [&](const std::vector<std::string>& part) {
        for (const auto& w : part) found(MakeFinding(Finding::Severity::WARNING, w));
    };
    std::vector<std::string> errors;
    const MapCatalog catalog = MapCatalog::Load(ResourcePaths::Root(), errors);
    add(errors);
    add(CheckItems());
    add(CheckIds());
    add(rules.Errors());
    add(CheckNpcs(rules.Get()));
    add(CheckTriggers(rules.Get()));
    add(CheckDisplay());
    FallbackImages images(ResourcePaths::Root());   // as the game finds them: also from assets-from.txt's folder
    add(CheckMaps(catalog));
    add(CheckWarps(catalog));
    add(CheckImages(catalog, images));
    add(CheckScreenPictures(images));
    add(CheckMusic(catalog));
    MapChecks::MapSet maps(catalog);
    std::vector<std::string> zones;
    for (const auto& d : MapChecks::ZoneErrors(maps)) zones.push_back("zones.json:" + std::to_string(d.line) + ": " + d.text);
    add(zones);
    std::vector<std::string> starts;
    for (const auto& d : MapChecks::StartErrors(maps))
        starts.push_back((GameFile::Exists(ResourcePaths::Root()) ? "game.json:" + std::to_string(d.line) + ": " : "") + d.text);
    add(starts);
    std::vector<std::string> walled;
    for (const auto& d : MapChecks::ReachErrors(maps))
        walled.push_back(fs::u8path(d.file).filename().u8string() + ":" + std::to_string(d.line) + ": " + d.text);
    add(walled);
    add(rules.Definition().CheckStory(rules.Get(), reach));
    add(outline.problems);
    if (found) warn(outline.warnings);
    if (found) warn(CheckShops(rules));
    if (found) warn(CheckWarnings(catalog, images));
    return all;
}

int CheckCommand(const ParsedArgs& args, std::ostream& out, size_t maxMoves) {
    size_t problems = 0, warnings = 0;
    const auto print = [&](const Finding& f) {
        const bool problem = f.severity == Finding::Severity::PROBLEM;
        ++(problem ? problems : warnings);
        out << (problem ? "" : "warning: ") << f.Text() << std::endl;   // seen at once
    };
    CheckAll(print);
    std::string unchecked;
    if (problems == 0) {
        const StoryCheck search = SearchStory(StorySearch::CAP, args.flags.count("--full") ? 0 : maxMoves);
        for (const auto& w : search.warnings) print(MakeFinding(Finding::Severity::WARNING, w));
        for (const auto& n : search.notes) out << "note: " << n << std::endl;
        for (const auto& u : search.unchecked) unchecked += (unchecked.empty() ? "" : "; ") + u;
    } else {
        out << "the story wasn't played to look for what one order of play loses for good: there are problems to fix first\n";
    }
    out << (problems != 0 ? std::to_string(problems) + " problem(s)" : unchecked.empty() ? "OK: no problems" : "INCOMPLETE: no problems");
    if (warnings != 0) out << " (" << warnings << (warnings == 1 ? " warning)" : " warnings)");
    out << " in " << ResourcePaths::Root();
    if (!unchecked.empty()) out << ", but not everything was checked: " << unchecked;
    out << std::endl;
    return problems != 0 ? 1 : unchecked.empty() ? 0 : 3;
}

StorySearch::Setup SearchSetup(GameRuleSet& rules, SearchScreen& screen, const StoryIndex& index, int cap) {
    std::set<std::string> menu;   // screens the start menu opens at any time
    for (const auto& s : rules.Definition().Screens())
        if (!s.menuLabel.empty()) menu.insert(s.name);
    return {ResourcePaths::Root(), rules.Definition().Start().map, rules.Get(), rules.Dialogues(), rules.Context(), screen, index, menu, cap};
}

StoryCheck SearchStory(int cap, size_t maxMoves) {
    SearchScreen screen;
    GameRuleSet rules(&screen);
    const StoryIndex index = rules.Story();
    StorySearch::Setup setup = SearchSetup(rules, screen, index, cap);
    setup.maxMoves = maxMoves;
    StoryCheck check;
    check.result = StorySearch::Run(setup);
    const StorySearch::Result& r = check.result;
    for (const auto& lockout : r.lockouts) check.warnings.push_back(StorySearch::Describe(lockout, index, ResourcePaths::Root()));
    if (r.capped || r.spent) {
        std::string stopped = "the story search stopped after " +
                              (r.capped ? std::to_string(r.states) + " states" : std::to_string(r.moves) + " moves (\"--check --full\" plays on)");
        if (!r.busyWith.empty()) stopped += ", busy with " + r.busyWith;
        if (!r.reduced) stopped += "; every order was tried, since " + r.whyEveryOrder;
        check.unchecked.push_back(stopped);
    }
    if (r.cut) {
        std::string ways;
        for (const auto& way : r.notFollowed) ways += (ways.empty() ? "" : ", ") + way;
        check.unchecked.push_back("the story search left " + std::to_string(r.cut) + " way(s) unfollowed: " + ways);
    }
    if (!r.unbought.empty()) {
        std::string goods;
        for (const auto& item : r.unbought) {
            std::string sellers;
            for (const auto& e : index.Of("item", item))
                if (e.live && e.where.pointer.size() >= 5 && e.where.pointer.compare(e.where.pointer.size() - 5, 5, "/shop") == 0)
                    sellers += (sellers.empty() ? "" : ", ") + e.label;
            goods += (goods.empty() ? "" : "; ") + ("the item \"" + item + "\"") + (sellers.empty() ? "" : " (" + sellers + ")");
        }
        check.unchecked.push_back("what shops sell wasn't bought: " + goods);
    }
    if (!r.unsold.empty()) {
        std::string things;
        for (const auto& item : r.unsold) things += (things.empty() ? "\"" : ", \"") + item + "\"";
        check.unchecked.push_back("what the player can sell wasn't sold: " + things);
    }
    std::string over;   // the endings something leads to that end the game
    for (const auto& e : rules.Outline().GameEndings())
        if (const auto uses = index.Of("ending", e.id); !e.goOn && std::any_of(uses.begin(), uses.end(), [](const auto& u) { return u.use == StoryIndex::Use::SETS; }))
            over += (over.empty() ? "" : ", ") + e.id;
    if (!over.empty())
        check.notes.push_back("the story was played on after the endings that end the game (" + over +
                              "): what one cuts off isn't noticed, and a warning may be about something that no longer matters there");
    return check;
}

// ---- Schemas ----

namespace {

// The JSON Schema of an argument. Only types and the code's constants: names
// from data files would make the committed schemas stale with every new clue.
json SpecSchema(const ArgSpec& s) {
    using T = ArgSpec::Type;
    const json name = {{"type", "string"}, {"minLength", 1}};
    switch (s.type) {
    case T::JSON: return json::object();
    case T::NAME: return name;
    case T::NAMES: return {{"anyOf", {name, {{"type", "array"}, {"minItems", 1}, {"items", name}}}}};
    case T::ITEM:
        return {{"anyOf",
                 {name,
                  {{"type", "object"},
                   {"required", {"item"}},
                   {"additionalProperties", false},
                   {"properties", {{"item", name}, {"count", {{"type", "integer"}, {"minimum", 1}}}}}}}}};
    case T::MAP_CELL: return {{"type", "string"}, {"pattern", "^\\S+ -?[0-9]+ -?[0-9]+$"}};
    case T::LINES: return {{"type", {"string", "array"}}, {"items", {{"type", "string"}}}};
    case T::ENUM: return {{"enum", s.values}};
    case T::INTEGER: {
        json j = {{"type", "integer"}};
        if (s.min) j["minimum"] = *s.min;
        if (s.max) j["maximum"] = *s.max;
        return j;
    }
    case T::BOOL: return {{"type", "boolean"}};
    case T::OBJECT: {
        json j = {{"type", "object"}, {"additionalProperties", false}, {"properties", json::object()}};
        json required = json::array();
        for (const auto& f : s.fields) {
            j["properties"][f.key] = SpecSchema(f);
            if (!f.optional) required.push_back(f.key);
        }
        if (!required.empty()) j["required"] = required;
        return j;
    }
    case T::LIST: return {{"type", "array"}, {"items", s.fields.empty() ? json::object() : SpecSchema(s.fields[0])}};
    }
    return json::object();
}

json KindProperties(const Rules& rules, const std::vector<std::string>& kinds) {
    json props = json::object();
    for (const auto& kind : kinds) {
        json p = json::object();
        if (const KindInfo* info = rules.Info(kind)) {
            p = SpecSchema(info->spec);
            p["description"] = info->summary + ". Argument: " + info->argument;
        }
        props[kind] = p;
    }
    return props;
}

json Definitions(const Rules& rules) {
    json defs;
    std::vector<std::string> plainConditions, plainEffects;
    for (const auto& k : rules.ConditionKinds())
        if (k != "all" && k != "any" && k != "not") plainConditions.push_back(k);
    for (const auto& k : rules.EffectKinds())
        if (k != "if") plainEffects.push_back(k);

    json condition = {{"type", "object"}, {"minProperties", 1}, {"maxProperties", 1}, {"additionalProperties", false}};
    condition["properties"] = KindProperties(rules, plainConditions);
    condition["properties"]["all"] = {{"description", "true if every condition holds"}, {"$ref", "#/definitions/conditions"}};
    condition["properties"]["any"] = {{"description", "true if at least one condition holds"}, {"$ref", "#/definitions/conditions"}};
    condition["properties"]["not"] = {{"description", "true if the condition doesn't hold"}, {"$ref", "#/definitions/condition"}};
    defs["condition"] = condition;
    defs["conditions"] = {{"description", "A condition or a list of them (all must hold)"},
                          {"anyOf", {{{"$ref", "#/definitions/condition"}},
                                     {{"type", "array"}, {"items", {{"$ref", "#/definitions/condition"}}}}}}};

    json effect = {{"type", "object"}, {"minProperties", 1}, {"additionalProperties", false}};
    effect["properties"] = KindProperties(rules, plainEffects);
    effect["properties"]["if"] = {{"description", "with \"then\" and/or \"else\": runs one of them"},
                                  {"$ref", "#/definitions/conditions"}};
    effect["properties"]["then"] = {{"$ref", "#/definitions/effects"}};
    effect["properties"]["else"] = {{"$ref", "#/definitions/effects"}};
    defs["effect"] = effect;
    defs["effects"] = {{"description", "An effect or a list of them, run in order"},
                       {"anyOf", {{{"$ref", "#/definitions/effect"}},
                                  {{"type", "array"}, {"items", {{"$ref", "#/definitions/effect"}}}}}}};
    return defs;
}

}  // namespace

json NpcsSchema(const Rules& rules) {
    json npc = {{"type", "object"}, {"required", {"id"}}};
    npc["properties"] = {
        {"id", {{"type", "integer"}, {"description", "Unique across props, NPCs and items; placed in a _props.csv"}}},
        {"name", {{"type", "string"}, {"description", "Who this is, for people and the editor (optional); the game doesn't show it"}}},
        {"texture", {{"type", "string"}, {"description", "Sprite name in Resources/npcs (<texture>_Down.png)"}}},
        {"visibleIf", {{"description", "Shown only while these hold"}, {"$ref", "#/definitions/conditions"}}},
        {"looks",
         {{"type", "array"},
          {"description", "Drawn as the first whose \"if\" holds, else as \"texture\""},
          {"items",
           {{"type", "object"},
            {"required", {"texture"}},
            {"additionalProperties", false},
            {"properties", {{"if", {{"$ref", "#/definitions/conditions"}}}, {"texture", {{"type", "string"}}}}}}}}},
        {"dialogue",
         {{"type", {"array", "string"}},
          {"description", "The first entry whose \"if\" holds is said (no \"if\" = always); or the id of a dialogue in dialogues.json"},
          {"items",
           {{"type", "object"},
            {"required", {"lines"}},
            {"additionalProperties", false},
            {"properties",
             {{"if", {{"$ref", "#/definitions/conditions"}}},
              {"lines", {{"type", "array"}, {"items", {{"type", "string"}}}}}}}}}}},
        {"then", {{"description", "Run when the dialogue closes"}, {"$ref", "#/definitions/effects"}}},
        {"flagOnInteract", {{"type", "string"}, {"description", "Set when the NPC walks up to the player (line of sight)"}}},
    };
    json schema = {{"$schema", "http://json-schema.org/draft-07/schema#"},
                   {"title", "npcs.json"},
                   {"type", "object"},
                   {"required", {"npcs"}},
                   {"properties", {{"$schema", {{"type", "string"}}}, {"npcs", {{"type", "array"}, {"items", npc}}}}}};
    schema["definitions"] = Definitions(rules);
    return schema;
}

json TriggersSchema(const Rules& rules) {
    json trigger = {{"type", "object"}, {"required", {"id", "on", "then"}}};
    trigger["properties"] = {
        {"id", {{"type", "string"}, {"description", "Unique; fired \"once\" triggers are saved by id"}}},
        {"on", {{"enum", rules.EventTypes()}, {"description", "The event that runs it"}}},
        {"if", {{"$ref", "#/definitions/conditions"}}},
        {"then", {{"$ref", "#/definitions/effects"}}},
        {"once", {{"type", "boolean"}}},
    };
    // Each event allows its own fields as filters ("map": "Study").
    json perEvent = json::array();
    std::string events;
    for (const auto& type : rules.EventTypes()) {
        json allowed = {"id", "on", "if", "then", "once"};
        json fieldProps = json::object();
        const EventInfo* info = rules.Event(type);
        for (const auto& field : *rules.EventFields(type)) {
            allowed.push_back(field);
            json p = {{"type", {"string", "integer", "boolean"}}};
            if (info)
                for (const auto& spec : info->fields)
                    if (spec.key == field) p = SpecSchema(spec);
            p["description"] = "Only when the event's " + field + " is this";
            fieldProps[field] = p;
        }
        if (info) events += (events.empty() ? ": " : "; ") + type + " when " + info->summary;
        perEvent.push_back({{"if", {{"properties", {{"on", {{"const", type}}}}}}},
                            {"then", {{"propertyNames", {{"enum", allowed}}}, {"properties", fieldProps}}}});
    }
    trigger["allOf"] = perEvent;
    trigger["properties"]["on"]["description"] = "The event that runs it" + events;
    json schema = {{"$schema", "http://json-schema.org/draft-07/schema#"},
                   {"title", "triggers.json"},
                   {"type", "object"},
                   {"required", {"triggers"}},
                   {"properties", {{"$schema", {{"type", "string"}}}, {"triggers", {{"type", "array"}, {"items", trigger}}}}}};
    schema["definitions"] = Definitions(rules);
    return schema;
}

json DialoguesSchema(const Rules& rules) {
    const json name = {{"type", "string"}};
    const json lines = {{"description", "A line or a list of lines"}, {"type", {"string", "array"}}, {"items", name}};
    const json conditions = {{"$ref", "#/definitions/conditions"}}, effects = {{"$ref", "#/definitions/effects"}};
    json choice = {{"type", "object"}, {"required", {"text"}}, {"additionalProperties", false}};
    choice["properties"] = {{"text", name}, {"if", conditions}, {"then", effects},
                            {"goto", {{"type", "string"}, {"description", "The next node; none = the dialogue ends"}}}};
    json node = {{"type", "object"}, {"additionalProperties", false}};
    node["properties"] = {
        {"lines", lines},
        {"then", {{"description", "Run when the lines have been said"}, {"$ref", "#/definitions/effects"}}},
        {"choices", {{"type", "array"}, {"items", choice}}},
        {"present", {{"type", "object"}, {"required", {"default"}}, {"additionalProperties", name},
                     {"description", "Lets the player show something: its id -> the node that answers, and \"default\" for the rest"}}},
        {"goto", {{"type", "string"}, {"description", "The next node, when there is no choice to make"}}},
    };
    json start = {{"type", "object"}, {"required", {"node"}}, {"additionalProperties", false}};
    start["properties"] = {{"if", conditions}, {"node", name}};
    json dialogue = {{"type", "object"}, {"required", {"id", "start", "nodes"}}, {"additionalProperties", false}};
    dialogue["properties"] = {
        {"id", name},
        {"start", {{"description", "The first node, or a list: the first entry whose \"if\" holds"},
                   {"type", {"string", "array"}}, {"items", start}}},
        {"nodes", {{"type", "object"}, {"additionalProperties", node}}},
    };
    json schema = {{"$schema", "http://json-schema.org/draft-07/schema#"},
                   {"title", "dialogues.json"},
                   {"type", "object"},
                   {"required", {"dialogues"}},
                   {"properties", {{"$schema", name}, {"dialogues", {{"type", "array"}, {"items", dialogue}}}}}};
    schema["definitions"] = Definitions(rules);
    return schema;
}

namespace {
json ZonesSchema() {
    return json::parse(R"({
      "$schema": "http://json-schema.org/draft-07/schema#",
      "title": "zones.json", "type": "object", "required": ["zones"],
      "properties": {
        "$schema": {"type": "string"},
        "zones": {"type": "array", "items": {
          "type": "object", "required": ["id", "map", "x", "y"], "additionalProperties": false,
          "properties": {
            "id": {"type": "string", "description": "What a trigger names: \"on\": \"ZoneEntered\", \"zone\": id"},
            "map": {"type": "string"},
            "x": {"type": "integer", "minimum": 0, "description": "The top left cell; the map viewer shows it"},
            "y": {"type": "integer", "minimum": 0},
            "w": {"type": "integer", "minimum": 1, "description": "In cells; 1 if left out"},
            "h": {"type": "integer", "minimum": 1}}}}}})");
}
}  // namespace

json StorySchema(const Rules& rules) {
    const json text = {{"type", "string"}}, id = {{"type", "string"}, {"minLength", 1}};
    json quest = {{"type", "object"}, {"required", {"id"}}, {"additionalProperties", false}};
    quest["properties"] = {{"id", id},
                           {"title", text},
                           {"main", {{"type", "boolean"}, {"description", "The quest the game is about"}}}};
    json situation = {{"type", "object"}, {"required", {"id"}}, {"additionalProperties", false}};
    situation["properties"] = {
        {"id", {{"type", "string"}, {"minLength", 1}, {"description", "What the condition \"situation\" and SituationReached triggers name"}}},
        {"quest", {{"type", "string"}, {"description", "The id of one of \"quests\""}}},
        {"title", {{"type", "string"}, {"description", "A heading for people and the story view"}}},
        {"about", {{"type", "string"}, {"description", "What happens here, for people"}}},
        {"after",
         {{"description", "Situations reached before this one can be"},
          {"anyOf", {id, {{"type", "array"}, {"items", id}}}}}},
        {"when", {{"description", "Reached once these hold (and \"after\" is reached); none = at once"},
                  {"$ref", "#/definitions/conditions"}}},
        {"ends", {{"type", "boolean"}, {"description", "This ends its quest"}}},
    };
    json flag = {{"type", "object"}, {"additionalProperties", false}};
    flag["properties"] = {{"about", {{"type", "string"}, {"description", "What it means"}}},
                          {"situation", {{"type", "string"}, {"description", "The situation it belongs to"}}},
                          {"was", {{"type", "array"},
                                   {"items", {{"type", "string"}}},
                                   {"description", "Names it had before: saves made then are carried over"}}},
                          {"choice", {{"type", "boolean"}, {"description", "It remembers an answer the player gives: --check doesn't call it missed"}}}};
    const json lines = {{"anyOf", {text, {{"type", "array"}, {"items", text}}}}};
    json page = {{"type", "object"}, {"required", {"lines"}}, {"additionalProperties", false}};
    page["properties"] = {{"if", {{"description", "Decided when the ending is shown; none = always"}, {"$ref", "#/definitions/conditions"}}},
                          {"lines", lines},
                          {"else", lines}};
    page["properties"]["else"]["description"] = "Shown instead if the \"if\" doesn't hold; none = the page is left out";
    json ending = {{"type", "object"}, {"required", {"id", "title"}}, {"additionalProperties", false}};
    ending["properties"] = {
        {"id", {{"type", "string"}, {"minLength", 1}, {"description", "What the effect \"ending\" names"}}},
        {"title", {{"type", "string"}, {"minLength", 1}, {"description", "Shown at the top of each of its pages"}}},
        {"goOn", {{"type", "boolean"}, {"description", "The player goes on after it; left out, the game is over"}}},
        {"once", {{"type", "boolean"}, {"description", "Only with goOn: shown the first time only"}}},
        {"pages", {{"type", "array"}, {"items", page}}}};
    json schema = {
        {"$schema", "http://json-schema.org/draft-07/schema#"},
        {"title", "story.json"},
        {"type", "object"},
        {"required", {"situations"}},
        {"additionalProperties", false},
        {"properties",
         {{"$schema", text},
          {"quests", {{"type", "array"}, {"items", quest}}},
          {"situations", {{"type", "array"}, {"items", situation}}},
          {"endings", {{"type", "array"}, {"items", ending}, {"description", "How the game can end; the effect \"ending\" shows one"}}},
          {"flags", {{"type", "object"}, {"additionalProperties", flag}, {"description", "What each flag means: name -> about it"}}},
          {"strictFlags", {{"type", "boolean"}, {"description", "--check wants every flag the content uses listed in \"flags\""}}}}}};
    schema["definitions"] = Definitions(rules);
    return schema;
}

std::vector<std::pair<std::string, json>> AllSchemas(const GameRuleSet& rules) {
    std::vector<std::pair<std::string, json>> all = {{"npcs", NpcsSchema(rules.Get())},
                                                     {"triggers", TriggersSchema(rules.Get())},
                                                     {"dialogues", DialoguesSchema(rules.Get())},
                                                     {"zones", ZonesSchema()},
                                                     {"story", StorySchema(rules.Get())},
                                                     {"game", GameFile::Schema()}};
    for (auto& own : rules.Definition().Schemas()) all.push_back(std::move(own));
    return all;
}

// ---- Story report ----

namespace {

// Each label once, in the order first seen.
std::string Join(const std::vector<std::string>& v) {
    std::vector<std::string> seen;
    for (const auto& e : v)
        if (std::find(seen.begin(), seen.end(), e) == seen.end()) seen.push_back(e);
    if (seen.empty()) return "—";
    std::string s;
    for (const auto& e : seen) s += (s.empty() ? "" : "; ") + e;
    return s;
}

std::string MermaidId(const std::string& s) {
    std::string id;
    for (char c : s) id += std::isalnum(static_cast<unsigned char>(c)) ? c : '_';
    return id;
}

// A node's text: Mermaid ends a label at a quote, so quotes become #quot;.
std::string MermaidText(const std::string& s) {
    std::string out;
    for (char c : s) out += c == '"' ? std::string("#quot;") : std::string(1, c);
    return "\"" + out + "\"";
}

}  // namespace

std::string StoryReport(const GameRuleSet& rules) {
    const StoryIndex story = rules.Story();
    using Use = StoryIndex::Use;

    std::ostringstream out;
    out << "# Story report\n\nWhere each thing is set and read, from npcs.json, dialogues.json, "
           "triggers.json, the maps and the game's own files.\n";
    std::vector<std::string> warnings, unused;
    for (const std::string& topic : story.Topics()) {
        out << "\n## " << static_cast<char>(std::toupper(static_cast<unsigned char>(topic[0]))) << topic.substr(1) << "s\n\n| " << topic
            << " | set by | read by | cleared by |\n| --- | --- | --- | --- |\n";
        for (const auto& [key, entries] : story.Things()) {
            if (key.first != topic) continue;
            std::vector<std::string> sets, reads, clears;
            bool liveSet = false, liveRead = false;
            for (const auto& e : entries) {
                (e.use == Use::SETS ? sets : e.use == Use::READS ? reads : clears).push_back(e.label);
                liveSet = liveSet || (e.use == Use::SETS && e.live);
                liveRead = liveRead || (e.use == Use::READS && e.live);
            }
            out << "| `" << key.second << "` | " << Join(sets) << " | " << Join(reads) << " | " << Join(clears) << " |\n";
            if (liveRead && !liveSet)
                warnings.push_back(topic + " `" + key.second + "` is read but nothing sets it" +
                                   (sets.empty() ? "" : " on a map") + ": " + Join(reads));
            // A situation needs nobody to react to it: it marks how far the story has come.
            if (liveSet && !liveRead && story.Readable(topic) && topic != "situation")
                unused.push_back(topic + " `" + key.second + "`");
        }
    }

    out << "\n## Dialogues\n\n| dialogue | started by |\n| --- | --- |\n";
    std::map<std::string, std::vector<std::string>> starts;
    for (const auto& s : story.Starts()) starts[s.dialogue].push_back(s.label);
    for (const auto& [dialogue, by] : starts) out << "| `" << dialogue << "` | " << Join(by) << " |\n";

    out << "\n## Triggers\n\n| trigger | on | when | once |\n| --- | --- | --- | --- |\n";
    for (const auto& t : story.Triggers()) {
        std::string when;
        for (const auto& [field, value] : t.fields) when += (when.empty() ? "" : ", ") + field + " " + value;
        out << "| `" << t.id << "` | " << t.on << " | " << (when.empty() ? "—" : when) << " | " << (t.once ? "yes" : "no") << " |\n";
    }

    out << "\n## Problems\n\n";
    if (warnings.empty()) out << "None: everything that is read is set somewhere.\n";
    for (const auto& w : warnings) out << "- " << w << "\n";
    out << "\n## Set but never read\n\nNot errors (they may be for later), but nothing reacts to them yet.\n\n";
    if (unused.empty()) out << "None.\n";
    for (const auto& u : unused) out << "- " << u << "\n";
    out << "\n## Does nothing\n\nFields the game never acts on.\n\n";
    if (story.DoesNothing().empty()) out << "None.\n";
    for (const auto& idle : story.DoesNothing()) out << "- " << idle.label << ": " << idle.why << " (`" << idle.where.Text() << "`)\n";

    out << "\n## Graph\n\n```mermaid\nflowchart LR\n";
    for (const auto& [key, entries] : story.Things()) {
        if (key.first == "item") continue;
        const std::string node = MermaidId(key.first + "_" + key.second);
        out << "  " << node << "{{" << MermaidText(key.first + ": " + key.second) << "}}\n";
        std::vector<std::string> done;
        for (const auto& e : entries) {
            if (e.use == Use::CLEARS) continue;
            const std::string edge = (e.use == Use::SETS ? "s" : "r") + e.label;
            if (std::find(done.begin(), done.end(), edge) != done.end()) continue;
            done.push_back(edge);
            if (e.use == Use::SETS) out << "  " << MermaidId(e.label) << "[" << MermaidText(e.label) << "] --> " << node << "\n";
            else out << "  " << node << " --> " << MermaidId(e.label) << "[" << MermaidText(e.label) << "]\n";
        }
    }
    for (const auto& [dialogue, by] : starts) {
        const std::string node = MermaidId("dialogue \"" + dialogue + "\"");
        for (const auto& label : by)
            out << "  " << MermaidId(label) << "[" << MermaidText(label) << "] --> " << node << "["
                << MermaidText("dialogue \"" + dialogue + "\"") << "]\n";
    }
    out << "```\n";
    return out.str();
}

// ---- Map as text ----

std::string MapText(const std::string& mapName, std::string& error) {
    const auto names = MapNames();
    if (!std::binary_search(names.begin(), names.end(), mapName)) {
        error = "no map \"" + mapName + "\" in " + ResourcePath("/maps");
        if (const std::string closest = ClosestName(mapName, names); !closest.empty())
            error += "; did you mean \"" + closest + "\"?";
        return "";
    }
    const MapLayer ground = Layer(mapName, "ground"), props = Layer(mapName, "props");
    std::map<int, bool> tileWalkable, propWalkable;
    for (const auto& t : List(LoadJson("data/tiles.json", nullptr), "tiles"))
        if (const auto id = Fields(t).Id()) tileWalkable[*id] = Fields(t).Bool("walkable", true);
    for (const auto& p : List(LoadJson("data/props.json", nullptr), "props"))
        if (const auto id = Fields(p).Id()) propWalkable[*id] = Fields(p).Bool("walkable", true);
    std::map<int, json> npcs;
    for (const auto& n : List(LoadJson("data/npcs.json", nullptr), "npcs"))
        if (const auto id = Fields(n).Id()) npcs[*id] = n;
    std::map<int, std::string> items;
    for (const auto& i : List(LoadJson("data/items.json", nullptr), "items"))
        if (const auto id = Fields(i).Id()) items[*id] = Fields(i).Text("name", "?");
    std::map<std::pair<int, int>, std::string> warps;
    for (const auto& w : ReadWarps(nullptr))
        if (w.from == mapName)
            warps[{w.fx, w.fy}] = w.to + " " + std::to_string(w.tx) + " " + std::to_string(w.ty);

    std::ostringstream grid, legend;
    const int height = static_cast<int>(ground.size());
    const int width = height ? static_cast<int>(ground[0].size()) : 0;
    grid << mapName << " (" << width << "x" << height << ")\n    ";
    for (int x = 0; x < width; ++x) grid << (x % 10 == 0 ? char('0' + (x / 10) % 10) : ' ');
    grid << "\n    ";
    for (int x = 0; x < width; ++x) grid << char('0' + x % 10);
    grid << "\n";
    for (int y = 0; y < height; ++y) {
        grid << (y < 10 ? "  " : y < 100 ? " " : "") << y << " ";
        for (int x = 0; x < width; ++x) {
            const int tile = MapGrid::CellAt(ground, x, y, -1);
            const int prop = MapGrid::CellAt(props, x, y, -1);
            char c = tile == -1 || !tileWalkable.count(tile) ? ' ' : tileWalkable[tile] ? '.' : '#';
            if (warps.count({x, y})) {
                c = 'W';
                legend << "  W (" << x << ", " << y << ") warp to " << warps[{x, y}] << "\n";
            } else if (npcs.count(prop)) {
                c = 'N';
                const json& n = npcs[prop];
                legend << "  N (" << x << ", " << y << ") " << NpcLabel(n) << ": \"" << NpcOpeningLine(n) << "\"\n";
            } else if (items.count(prop)) {
                c = 'i';
                legend << "  i (" << x << ", " << y << ") item " << items[prop] << "\n";
            } else if (propWalkable.count(prop) && !propWalkable[prop]) {
                c = 'X';
            }
            grid << c;
        }
        grid << "\n";
    }
    grid << "\n  . floor   # wall or solid tile   X solid prop   (blank) nothing\n";
    return grid.str() + legend.str();
}

}  // namespace ContentTools
