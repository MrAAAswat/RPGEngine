#include "LookAtPage.hpp"

#include "ContentTools.hpp"
#include "GameContext.hpp"
#include "RuleForm.hpp"
#include "Triggers.hpp"
#include "Zones.hpp"

#include <algorithm>

using nlohmann::json;
using nlohmann::ordered_json;

namespace {

void Read(const json& conditions, LookAtPage::Asked& asked) {
    if (conditions.is_array()) {
        for (const auto& c : conditions) Read(c, asked);
        return;
    }
    if (!conditions.is_object()) return;
    for (const auto& [kind, arg] : conditions.items()) {
        if (kind == "all" || kind == "any" || kind == "not") {
            Read(arg, asked);
        } else if (kind == "flag" || kind == "not_flag") {
            for (const auto& name : ArgValue::List(arg)) asked.flags.insert(name);
        } else if (kind == "has_item") {
            const auto item = ArgValue::Item(arg);
            int& most = asked.items[item.item];
            most = std::max(most, item.count);
        } else {
            const std::string said = RuleForm::Describe(ordered_json{{kind, arg}}, RuleForm::Mode::CONDITIONS);
            if (std::find(asked.others.begin(), asked.others.end(), said) == asked.others.end()) asked.others.push_back(said);
        }
    }
}

// Remembers the endings asked for; everything else that needs the screen is nothing here.
class Listening : public ActionScreen {
public:
    void OpenShop(const std::vector<ShopItem>&) override {}
    void Warp(const std::string&, int, int) override {}
    void StartDialogue(const std::string&) override {}
    void OpenScreen(const std::string&) override {}
    void ShowEnding(const std::string& id) override { asked.push_back(id); }
    std::vector<std::string> asked;
};

constexpr int MAX_EVENTS = 200;   // triggers that set each other off for ever

}  // namespace

namespace LookAtPage {

Asked AskedBy(const StoryEnding& ending) {
    Asked asked;
    for (const auto& page : ending.pages) Read(page.whenWritten, asked);
    return asked;
}

std::string Script(const StoryEnding& ending, const Ticks& ticks, End end, bool atStart) {
    const Asked asked = AskedBy(ending);
    json steps = json::array();
    std::string expect;
    for (const auto& flag : asked.flags) {
        const bool on = ticks.flags.count(flag) > 0;
        steps.push_back({{on ? "set_flag" : "clear_flag", flag}});
        if (on) expect += "expect flags." + flag + " true\n";
    }
    for (const auto& [item, count] : asked.items) {
        const json some = {{"item", item}, {"count", count}};
        if (ticks.items.count(item) > 0) {
            steps.push_back({{"give_item", some}});
            expect += "expect items." + item + " " + std::to_string(count) + "\n";
        } else {
            steps.push_back({{"if", {{{"has_item", some}}}}, {"then", {{{"take_item", some}}}}});
        }
    }
    steps.push_back({{"ending", ending.id}});

    std::string s = "# Look at the page of the ending " + ending.id + ".\n"
                    "# Written by the story view (LookAtPage::Script); a new game, so no save is touched.\n"
                    "wait_until state TITLE max 600\n"
                    "press Z                     # New game (the run's user folder has no saves)\n";
    if (atStart) s += "settle                      # what the game says as it starts, up to this page: it is over then\n";
    else s += "wait_until state OVERWORLD max 600\n"
              "settle                      # what the game says as it starts\n"
              "do " + steps.dump() + "\n";
    if (end == End::PLAY) return s + "play\n";
    return s + "wait_until screen.id " + ending.id + " max 600\n" + expect + "dump page\n";
}

std::string FileName(const std::string& ending) { return "ending_" + ending + ".play"; }

std::string OverAtStart() {
    Listening screen;
    ContentTools::GameRuleSet game(&screen);
    GameContext& now = game.Context();
    const FlagsGuard flags(now);   // they are everybody's
    now.ClearFlags();
    now.TakeEvents();
    std::vector<std::string> ignored;
    Triggers triggers;
    triggers.Define(LoadDataFile("triggers.json", ignored), game.Get(), ignored);
    Zones zones;
    zones.Define(LoadDataFile("zones.json", ignored), ignored);
    Story* story = now.GetModule<Story>();
    const StartPosition start = game.Definition().Start();
    now.Emit({"MapEntered", {{"map", start.map}}});
    for (const auto& entered : zones.Enter(start.map, start.x, start.y)) now.Emit(entered);
    for (int i = 0; i < MAX_EVENTS; ++i) {
        story->Update(now, game.Get());
        if (now.Events().empty()) break;
        EffectResult said;
        triggers.HandleNext(now, game.Get(), said, [] { return false; });
    }
    for (const auto& id : screen.asked)
        if (const StoryEnding* ending = story->FindEnding(id); ending && !ending->goOn) return id;
    return "";
}

}  // namespace LookAtPage
