#pragma once
// The story's outline (Resources/data/story.json, optional): the situations a
// story goes through, grouped in quests, and what its flags mean.
//
//   { "quests": [ { "id": "main", "title": "The case", "main": true } ],
//     "situations": [
//       { "id": "hired", "quest": "main", "title": "A file on the desk",
//         "when": [{ "flag": "took_file" }] },
//       { "id": "solved", "quest": "main", "after": ["hired"], "ends": true,
//         "when": [{ "flag": "named_the_thief" }] } ],
//     "flags": { "took_file": { "about": "Picked up the file", "situation": "hired",
//                               "was": ["took_folder"] } },
//     "endings": [
//       { "id": "home", "title": "Home", "pages": [
//           { "lines": ["You walk home."] },
//           { "if": [{ "flag": "burnt_it" }], "lines": ["..."], "else": ["..."] } ] } ] }
//
// A situation is reached the first time its `after` situations have all been
// reached and its `when` conditions hold (none = at once). It stays reached,
// even if the conditions stop holding, and the event SituationReached{situation}
// is emitted once. The condition `situation` asks whether one is reached.
// Which ones are reached is saved (the "story" section of a save); a loaded
// game catches up without events, so an old save fires no triggers.
//
// `ends` marks a situation that ends its quest; `main` the quest the game is
// about. `flags` is an optional registry of what each flag means; with
// "strictFlags": true, --check wants every flag the content uses listed there.
// A flag's "was" lists names it had before: a save made then is carried over
// to the new name when it loads (CarryOver), so renaming a flag is save-safe.
// "choice": true says it remembers an answer: the story search doesn't call it missed.
// An ending is pages of words, shown by the effect `ending` (Endings.hpp): then
// the game is over and the title comes back, or with "goOn" the player goes on.
// "once" (with "goOn" only) shows it the first time it is asked for; which ones
// were shown is saved.
// Nothing here is needed to run a game: without story.json there are no
// situations.
#include "GameContext.hpp"
#include "Rules.hpp"

#include <nlohmann/json.hpp>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

struct StoryQuest {
    std::string id, title;
    bool main = false;
};

struct StorySituation {
    std::string id, quest, title, about;
    std::vector<std::string> after;   // reached before this one can be
    Conditions when;
    nlohmann::json whenWritten;       // the "when" as story.json has it (null: none), for tools
    bool ends = false;
};

// Takes out each `after` that closes a circle (none of the situations in it could
// ever be reached), found from each situation in the list's order. Returns them:
// the situation, and the circle in words ("a after b after a").
std::vector<std::pair<std::string, std::string>> DropCircles(std::vector<StorySituation>& situations);

struct StoryFlag {
    std::string about, situation;   // either may be ""
    std::vector<std::string> was;   // its names before
    bool choice = false;            // a choice the player makes: meant to be missed
};

// A page's words: `lines` if its conditions hold (none = always), else `otherwise`.
struct EndingPage {
    Conditions when;
    nlohmann::json whenWritten;   // the "if" as story.json has it (null: none), for tools
    std::vector<std::string> lines, otherwise;
};

struct StoryEnding {
    std::string id, title;
    bool goOn = false;   // the player goes on after it; else the game is over
    bool once = false;   // shown the first time only
    std::vector<EndingPage> pages;
};

class Story : public GameModule {
public:
    // The situation and ending ids in `file` (story.json, or null), so that rules can
    // name them before the file is parsed (as DialogueLibrary::ReadIds).
    void ReadIds(const nlohmann::json& file);
    bool Knows(const std::string& situation) const;
    const std::vector<std::string>& Ids() const { return m_Ids; }
    bool KnowsEnding(const std::string& ending) const;
    const std::vector<std::string>& EndingIds() const { return m_EndingIds; }

    // Replaces the story with `file` (null: no story). Problems go to `errors`
    // ("story.json: situation \"x\": when[0]: ..."); broken parts are left out,
    // and an `after` that closes a circle is dropped.
    void Define(const nlohmann::json& file, const Rules& rules, std::vector<std::string>& errors,
                const std::string& fileName = "story.json");

    const std::vector<StoryQuest>& Quests() const { return m_Quests; }
    const std::vector<StorySituation>& Situations() const { return m_Situations; }   // in file order
    const std::map<std::string, StoryFlag>& Flags() const { return m_Flags; }
    // Old name -> the flag's name now, from the registry's "was".
    const std::map<std::string, std::string>& Renamed() const { return m_Renamed; }
    // Moves a loaded save's flags from their old names to the new ones.
    void CarryOver(GameContext& game) const;
    bool StrictFlags() const { return m_StrictFlags; }
    const StorySituation* Find(const std::string& id) const;
    const StoryQuest* FindQuest(const std::string& id) const;
    const std::vector<StoryEnding>& GameEndings() const { return m_Endings; }   // in file order
    const StoryEnding* FindEnding(const std::string& id) const;

    // Whether a `once` ending has been shown; MarkShown keeps nothing of any other.
    bool Shown(const std::string& ending) const { return m_Shown.count(ending) > 0; }
    void MarkShown(const std::string& ending);

    bool Reached(const std::string& id) const { return m_Reached.count(id) > 0; }
    std::vector<std::string> ReachedInOrder() const;   // file order
    // Whether a situation can be reached now: not yet reached, its `after` all
    // reached and its `when` holding.
    bool Ready(const StorySituation& s, const GameContext& game, const Rules& rules) const;
    // Reaches every situation that is ready, in file order, until none is;
    // emits SituationReached for each. Returns them in the order reached.
    std::vector<std::string> Update(GameContext& game, const Rules& rules);
    // The same without events: after loading a save.
    void CatchUp(const GameContext& game, const Rules& rules);

    // GameModule: {"reached": [ids, in file order], "shown": [`once` endings shown; left out if
    // none]}. Ids the story doesn't have are dropped on load.
    std::string SaveKey() const override { return "story"; }
    nlohmann::json Save() const override;
    void Load(const nlohmann::json& data) override;
    void Reset() override {
        m_Reached.clear();
        m_Shown.clear();
    }

private:
    void DefineEndings(const nlohmann::json& list, const Rules& rules, std::vector<std::string>& errors, const std::string& fileName);
    std::vector<std::string> Latch(const GameContext& game, const Rules& rules);

    std::vector<std::string> m_Ids, m_EndingIds;   // from ReadIds
    std::vector<StoryQuest> m_Quests;
    std::vector<StorySituation> m_Situations;
    std::map<std::string, StoryFlag> m_Flags;
    std::map<std::string, std::string> m_Renamed;
    bool m_StrictFlags = false;
    std::set<std::string> m_Reached;
    std::vector<StoryEnding> m_Endings;
    std::set<std::string> m_Shown;
};

// The condition situation: ID (true once it is reached), the event
// SituationReached{situation} and the name source "situation".
void RegisterStoryRules(Rules& rules, const Story& story);
