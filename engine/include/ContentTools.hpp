#pragma once
// Tools for people and agents who write game content (RPGEngine --check,
// --schema, --story-report, --map-text). No SDL or GL: they run without a
// window and are tested headlessly. Everything is read from ResourcePaths::Root().
#include "CommandLine.hpp"
#include "GameDefinition.hpp"
#include "Rules.hpp"
#include "Story.hpp"
#include "StoryIndex.hpp"
#include "StorySearch.hpp"
#include "Triggers.hpp"

#include <nlohmann/json.hpp>
#include <functional>
#include <iosfwd>
#include <string>
#include <vector>

class ImageSource;
class MapCatalog;
struct Diagnostic;

namespace ContentTools {

// The game as SetUpGame makes it, with a screen that does nothing: for
// checking and documenting content, not for playing. Load items.json first.
class GameRuleSet {
public:
    // `screen`: where effects that need the screen (warp, start_dialogue, open_screen,
    // shop) report to; none = nowhere. StorySearch passes a SearchScreen.
    explicit GameRuleSet(ActionScreen* screen = nullptr);
    ~GameRuleSet();
    const Rules& Get() const { return m_Rules; }
    const GameDefinition& Definition() const { return *m_Definition; }
    // The game state the rules work on (a player without sprites, the game's modules).
    GameContext& Context() { return *m_Game; }
    const DialogueLibrary& Dialogues() const { return m_Dialogues; }
    // What "present" in a dialogue asks for ("clue"); "" if the game has nothing to show.
    const std::string& PresentTopic() const { return m_Dialogues.Presentable().topic; }
    StoryReach Reach() const;   // from the game's start
    StoryIndex Story() const;   // where everything is set and read, the game's own files included
    const ::Story& Outline() const { return *m_Game->GetModule<::Story>(); }   // story.json
    // Problems in the files read on the way: dialogues.json and the game's own.
    const std::vector<std::string>& Errors() const { return m_Errors; }

private:
    class NoScreen : public ActionScreen {
    public:
        ActionScreen* to = nullptr;
        void OpenShop(const std::vector<ShopItem>& items) override {
            if (to) to->OpenShop(items);
        }
        void Warp(const std::string& map, int x, int y) override {
            if (to) to->Warp(map, x, y);
        }
        void StartDialogue(const std::string& id) override {
            if (to) to->StartDialogue(id);
        }
        void OpenScreen(const std::string& name) override {
            if (to) to->OpenScreen(name);
        }
        void ShowEnding(const std::string& id) override {
            if (to) to->ShowEnding(id);
        }
    };
    NoScreen m_Screen;
    std::unique_ptr<Character> m_Player;
    std::unique_ptr<GameDefinition> m_Definition;
    std::unique_ptr<GameContext> m_Game;
    std::vector<std::string> m_Errors;
    DialogueLibrary m_Dialogues;
    Rules m_Rules;
};

// ---- Maps and warps, shared by the checks and the map preview ----

// One line of maps/connections.txt: "from fx fy -> to tx ty".
struct Warp {
    int line;
    std::string from;
    int fx, fy;
    std::string to;
    int tx, ty;
    int fromCol = 1, toCol = 1;   // where each map's name is in the line
};
// Map names: every <Name>_ground.csv in <root>/maps, sorted.
std::vector<std::string> MapNames(const std::string& root);
std::vector<std::string> MapNames();   // in ResourcePaths::Root()
// connections.txt; malformed lines go to `errors` when it isn't null.
std::vector<Warp> ReadWarps(const std::string& root, std::vector<std::string>* errors);
std::vector<Warp> ReadWarps(std::vector<std::string>* errors);   // in ResourcePaths::Root()

// ---- --check: every problem as "file: where: problem" ----

std::vector<std::string> CheckNpcs(const Rules& rules);       // npcs.json
// triggers.json, the zones they name and the names their event fields give (a situation, a clue...).
std::vector<std::string> CheckTriggers(const Rules& rules);
// Event fields that name something the rules have a list of (Rules::AddNames)
// but name nothing in it: "situation": "x" of a SituationReached trigger.
std::vector<std::string> CheckTriggerNames(const std::vector<Trigger>& triggers, const Rules& rules);
// Shops that list a thing without a buyPrice above 0, which can't be bought there: warnings.
std::vector<std::string> CheckShops(const GameRuleSet& game);
std::vector<std::string> CheckItems();                        // items.json categories
std::vector<std::string> CheckIds();      // ids unique across props, NPCs and items
// Each map's layers: every cell a number, the same rectangle, known ids. And bgm_mapping.json.
std::vector<std::string> CheckMaps(const MapCatalog& catalog);
std::vector<std::string> CheckDisplay();  // display.json
// connections.txt: malformed lines, then every warp that can't work (MapChecks.hpp).
std::vector<std::string> CheckWarps(const MapCatalog& catalog);
// Images the game can't load or draw, and NPCs without a sprite.
std::vector<std::string> CheckImages(const MapCatalog& catalog, ImageSource& images);
// The pictures the engine's own screens (Resources/UI) and the player (Resources/player) are drawn with: not
// there, or the game can't load or draw them.
std::vector<std::string> CheckScreenPictures(ImageSource& images);
std::vector<std::string> PlayerPictures();   // Player::LoadSprites' names
const std::vector<std::string>& ScreenPictures();   // their names; a new one in the engine's code goes there too
// The music files bgm_mapping.json names (and what plays without a "DEFAULT") are there.
std::vector<std::string> CheckMusic(const MapCatalog& catalog);
// story.json against the rest of the content. Problems: a situation of any
// quest that can never be reached, a quest none of whose ends can be, a flag
// the content uses that "flags" doesn't list but that looks like a typo of one
// that is, with "strictFlags" every flag that isn't listed, and an ending whose
// way can't be walked. Warnings: a listed flag nothing uses, an ending nothing
// leads to, and one that may have only its title to show.
struct StoryFindings {
    std::vector<std::string> problems, warnings;
};
// `index` is read from `root` (a Resources folder), as `reach` is.
StoryFindings CheckStoryOutline(const ::Story& story, const StoryReach& reach, const StoryIndex& index, const std::string& root);
// Why a situation `reach` doesn't get can never be reached: "\"y\", before it,
// can't be" (the first of its `after` that can't), or "its \"when\" can never hold".
std::string WhyUnreachable(const StorySituation& s, const StoryReach& reach);
// What a check found, apart from its words: where it is, for a list that opens it.
struct Finding {
    enum class Severity { PROBLEM, WARNING };
    Severity severity = Severity::PROBLEM;
    std::string file;      // as its check names it: "npcs.json", "NTUT_props.csv"; "" if it names none
    int line = 0;          // 0: not known
    std::string message;   // what follows them

    std::string Text() const;   // the check's words, as --check prints them: "connections.txt:3: ..."
};
// `text` ("file: ...", "file:3: ..." or without either) taken apart.
Finding MakeFinding(Finding::Severity severity, const std::string& text);
std::vector<std::string> Texts(const std::vector<Finding>& findings);

// All of the above (loads items.json first): everything --check runs but the
// story search. Returns the problems. `found`, if given, is told of each finding
// as soon as its check is done, the warnings too: the story's, the shops', and CheckWarnings' last.
using Found = std::function<void(const Finding& finding)>;
std::vector<Finding> CheckAll(const Found& found = nullptr);

// The story played in every order on the game's rules (StorySearch): the
// result, --check's warnings (each lockout), and what of it wasn't checked, and
// why: the search stopped before the end, or left ways unfollowed.
struct StoryCheck {
    StorySearch::Result result;
    std::vector<std::string> warnings, unchecked;
    std::vector<std::string> notes;   // what it doesn't look for
};
StoryCheck SearchStory(int cap = StorySearch::CAP, size_t maxMoves = 0);
// The search's setup on the game's rules (`rules` made with `screen`, `index` its Story()).
StorySearch::Setup SearchSetup(GameRuleSet& rules, SearchScreen& screen, const StoryIndex& index, int cap = StorySearch::CAP);

// Things worth knowing that don't make --check fail: props so big that they
// pop in at the screen edge, and MapChecks::Warnings of every map.
std::vector<std::string> CheckWarnings(const MapCatalog& catalog, ImageSource& images);

// --check [DIR] [--full]: CheckAll, each finding printed to `out` as soon as it
// is found; then, if there is no problem, the story search, which stops after
// `maxMoves` moves unless --full is given. The last line says how it went. Returns the
// exit code: 0 everything checked and no problems, 1 problems, 3 no problems,
// but not everything was checked.
int CheckCommand(const ParsedArgs& args, std::ostream& out, size_t maxMoves = StorySearch::CHECK_MOVES);

// ---- --map-image and --map-palette: maps as pictures ----

// "tiles.json: tile 0: yOffset: ..." or "connections.txt:5: ..." as a Diagnostic in `folder`.
Diagnostic Locate(const std::string& message, const std::string& folder);

// The map a target names: a map name, either layer's CSV or a preview PNG, in
// any folder (with / or \\). "" if it isn't one of `mapNames`.
std::string MapTargetName(const std::string& target, const std::vector<std::string>& mapNames);
// The name in `names` that `name` is probably a typo of; "" if none is close.
// At most `maxWrong` letters added, dropped or changed (0: a third of them).
std::string ClosestName(const std::string& name, const std::vector<std::string>& names, size_t maxWrong = 0);
// What to say about a target that isn't a map.
std::string NotAMap(const std::string& target, const std::vector<std::string>& mapNames);
// Draw a map (or "all"), or the id palette, into PNGs. Problems and a summary
// line go to `out`. Return the exit code: 0 fine, 1 errors found (the picture
// is still written), 2 wrong arguments. `root`: "" = ResourcePaths::Root().
int MapImageCommand(const ParsedArgs& args, std::ostream& out, const std::string& root = "");
int MapPaletteCommand(const ParsedArgs& args, std::ostream& out, const std::string& root = "");

// ---- --compare-dumps: two runs of the play scripts, picture by picture ----

// Pairs the PNGs under `before` and `after` by their path and says how each
// pair differs (pixels, the largest change, where), what is in only one of
// them, and a last line "SAME: ..." or "DIFFERENT: ...". Returns 0 if no pair
// differs in more than `maxPixels` pixels and every dump has its pair, 1 if
// not, 2 if a folder is missing.
int CompareDumps(const std::string& before, const std::string& after, long maxPixels, std::ostream& out);
int CompareDumpsCommand(const ParsedArgs& args, std::ostream& out);

// ---- --schema: JSON Schemas generated from the registered rules ----

nlohmann::json NpcsSchema(const Rules& rules);
nlohmann::json TriggersSchema(const Rules& rules);
nlohmann::json DialoguesSchema(const Rules& rules);
nlohmann::json StorySchema(const Rules& rules);
// Every schema, the game's own included, by the name of its data file ("npcs").
std::vector<std::pair<std::string, nlohmann::json>> AllSchemas(const GameRuleSet& rules);

// ---- --story-report: where each flag, item and thing of the game is set and read ----

std::string StoryReport(const GameRuleSet& rules);

// ---- --map-text: a map as text, with a legend ----

// "" and an error in `error` if the map doesn't exist.
std::string MapText(const std::string& mapName, std::string& error);

}  // namespace ContentTools
