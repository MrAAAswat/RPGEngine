#include "Endings.hpp"

#include <algorithm>

using json = nlohmann::json;

namespace Endings {

std::vector<const StoryEnding*> ToShow(const Story& story, const std::vector<std::string>& asked) {
    std::vector<const StoryEnding*> show;
    const StoryEnding* over = nullptr;
    for (const auto& id : asked) {
        const StoryEnding* e = story.FindEnding(id);
        if (!e || (e->once && story.Shown(id))) continue;
        if (!e->goOn) over = over ? over : e;
        else if (std::find(show.begin(), show.end(), e) == show.end()) show.push_back(e);
    }
    if (over) show.push_back(over);
    return show;
}

std::vector<EndingSheet> Sheets(const std::vector<const StoryEnding*>& endings, const Rules& rules, const GameContext& game,
                                size_t rowsPerSheet, const std::function<std::string(const std::string&)>& wrap) {
    std::vector<EndingSheet> sheets;
    const size_t fits = std::max<size_t>(rowsPerSheet, 1);
    for (const StoryEnding* e : endings) {
        const size_t before = sheets.size();
        for (const auto& page : e->pages) {
            std::vector<std::string> rows;
            for (const auto& line : rules.Holds(page.when, game) ? page.lines : page.otherwise) {
                const std::string wrapped = wrap(line);
                for (size_t at = 0; at != std::string::npos;) {   // an empty line is an empty row
                    const size_t end = wrapped.find('\n', at);
                    rows.push_back(wrapped.substr(at, end == std::string::npos ? end : end - at));
                    at = end == std::string::npos ? end : end + 1;
                }
            }
            for (size_t i = 0; i < rows.size(); i += fits) {
                const auto first = rows.begin() + static_cast<std::ptrdiff_t>(i);
                const auto last = rows.begin() + static_cast<std::ptrdiff_t>(std::min(i + fits, rows.size()));
                sheets.push_back({e->id, e->title, {first, last}, !e->goOn});
            }
        }
        if (sheets.size() == before) sheets.push_back({e->id, e->title, {}, !e->goOn});
    }
    return sheets;
}

}  // namespace Endings

void RegisterEndingRules(Rules& rules, const Story& story, ActionScreen& screen) {
    rules.AddEffect(
        "ending", [&screen](GameContext&, const json& a, EffectResult&) { screen.ShowEnding(a.get<std::string>()); },
        [&story](const json& a) -> std::string {
            if (const std::string p = RuleArgs::CheckName(a); !p.empty()) return p;
            return story.KnowsEnding(a.get<std::string>()) ? "" : "no ending " + a.dump() + " in story.json";
        });
    rules.Describe("ending", {"shows an ending (story.json) as soon as nothing else is open; then the game is over, or goes on with \"goOn\"",
                              "\"ending_id\"", "ending", KindInfo::Use::SETS, ArgSpec::Name("ending")});
    rules.AddNames("ending", [&story] { return story.EndingIds(); });
}
