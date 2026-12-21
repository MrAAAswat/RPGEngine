#include "LostPropertyGame.hpp"

#include "LastTrainScreen.hpp"
#include "LedgerScreen.hpp"

std::unique_ptr<GameDefinition> MakeGame() { return std::make_unique<LostPropertyGame>(); }

void LostPropertyGame::SetUp(GameContext& game, Rules& rules, DialogueLibrary& dialogues, std::vector<std::string>& errors) {
    auto& lost = game.AddModule(std::make_unique<LostProperty>());
    lost.Define(LoadDataFile("lost.json", errors), errors);
    RegisterLostPropertyRules(rules, lost);
    m_Lost = &lost;

    Presentables things;
    things.topic = "item";
    things.prompt = "Hand something over.";
    things.back = "Not yet.";
    things.list = [&lost](const GameContext& g) {
        std::vector<std::pair<std::string, std::string>> list;
        for (const auto& t : lost.Things())
            if (g.ItemCount(t.item) > 0) list.emplace_back(t.item, t.item);
        return list;
    };
    things.exists = [&lost](const std::string& id) { return lost.Thing(id) != nullptr; };
    dialogues.SetPresentables(std::move(things));
}

std::string LostPropertyGame::AboutSave(const nlohmann::json& save) const {
    size_t served = 0;
    try {
        served = save.at("modules").at("lost_property").at("holders").size();
    } catch (const nlohmann::json::exception&) {   // nobody yet, or a save from somewhere else
    }
    static const char* const counts[] = {"Nobody has", "One person has", "Two people have", "Three people have", "Everybody has"};
    return std::string(counts[served < 4 ? served : 4]) + " what they came for.";
}

std::vector<std::string> LostPropertyGame::CheckStory(const Rules&, const StoryReach& reach) const {
    std::vector<std::string> problems;
    for (const auto& t : m_Lost->Things())
        if (!reach.Got("item", t.item)) problems.push_back("lost.json: thing \"" + t.item + "\": the player can never find it");
    if (!reach.Got("screen", "last_train")) problems.push_back("lost.json: nothing opens the screen \"last_train\", so the game can't end");
    return problems;
}

std::unique_ptr<GameScreen> LostPropertyGame::MakeScreen(const std::string& name, std::shared_ptr<Util::Renderer> renderer,
                                                         const Rules&, GameContext& game) {
    const LostProperty& lost = *game.GetModule<LostProperty>();
    if (name == "ledger") return std::make_unique<LedgerScreen>(renderer, lost, game);
    if (name == "last_train") return std::make_unique<LastTrainScreen>(renderer, lost);
    return nullptr;
}
