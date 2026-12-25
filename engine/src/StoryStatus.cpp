#include "StoryStatus.hpp"

#include "Character.hpp"
#include "ContentTools.hpp"
#include "ItemDatabase.hpp"
#include "RuleForm.hpp"
#include "StoryIndex.hpp"

#include <unordered_map>

using ordered_json = nlohmann::ordered_json;

namespace {

// Each condition of a situation's `when` (the entries of its list, or the one
// it is), in words, and whether it holds now.
void Explain(const StorySituation& s, const Rules& rules, const GameContext& game, StoryStatus::Situation& out) {
    if (s.whenWritten.is_null()) return;
    const ordered_json when(s.whenWritten);
    const RuleForm form(rules, RuleForm::Mode::CONDITIONS, when, "story.json: situation \"" + s.id + "\": when");
    for (const auto& [path, holds] : form.Explain(game)) {
        const ordered_json* entry = nullptr;
        if (when.is_array()) {
            if (path.size() < 2 || path.find('/', 1) != std::string::npos) continue;   // only the list's own entries
            const size_t i = std::stoul(path.substr(1));
            if (i < when.size()) entry = &when[i];
        } else if (path.empty()) {
            entry = &when;
        }
        if (!entry) continue;
        (holds ? out.holding : out.missing)
            .push_back(RuleForm::Describe(ordered_json::array({*entry}), RuleForm::Mode::CONDITIONS));
    }
}

}  // namespace

StoryStatus StoryStatusNow(const Story& story, const Rules& rules, const GameContext& game) {
    StoryStatus status;
    for (const auto& s : story.Situations()) {
        StoryStatus::Situation out;
        out.id = s.id;
        out.title = s.title;
        out.quest = s.quest;
        out.ends = s.ends;
        if (story.Reached(s.id)) {
            status.reached.push_back(std::move(out));
            continue;
        }
        for (const auto& before : s.after)
            if (!story.Reached(before)) out.waitingFor.push_back(before);
        Explain(s, rules, game, out);
        (out.waitingFor.empty() ? status.next : status.later).push_back(std::move(out));
    }
    return status;
}

namespace StoryStatusTools {

Ways FindWays() {
    SearchScreen screen;
    ContentTools::GameRuleSet rules(&screen);
    const StoryIndex index = rules.Story();
    StorySearch::Setup setup = ContentTools::SearchSetup(rules, screen, index);
    setup.ways = true;
    const StorySearch::Result result = StorySearch::Run(setup);
    return {result.ways, result.noWay, result.seconds};
}

std::string SetUp(GameContext& game, const Rules& rules, const StorySearch::Way& way) {
    game.RestoreFlags(way.flags);
    std::unordered_map<std::string, InventoryData> items;
    for (const auto& [item, count] : way.items) {
        if (count <= 0) continue;
        const ItemCategory category =
            ItemDatabase::Has(item) ? ItemDatabase::GetProperties(item).category : ItemCategory::GENERAL;
        items[item] = InventoryData{count, category};
    }
    game.Player().SetInventory(items);
    game.Player().SetMoney(way.money);
    const bool loaded = game.LoadModules(way.modules);
    if (Story* story = game.GetModule<Story>()) story->CatchUp(game, rules);
    game.TakeEvents();   // as after loading a save: nothing the way did happens again
    return loaded ? "" : "a module refused the way's state (see the log)";
}

}  // namespace StoryStatusTools
