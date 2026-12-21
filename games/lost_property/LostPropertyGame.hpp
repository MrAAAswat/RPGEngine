#pragma once
// "Lost Property": what it adds to the engine (GameDefinition).
#include "GameDefinition.hpp"
#include "LostProperty.hpp"

class LostPropertyGame : public GameDefinition {
public:
    std::string Title() const override { return "Lost Property"; }
    std::string SaveFolder() const override { return "LostProperty"; }
    StartPosition Start() const override { return {"Office", 4, 5}; }
    std::vector<ScreenInfo> Screens() const override { return {{"ledger", "LEDGER"}, {"last_train", ""}}; }
    bool HasBag() const override { return false; }   // the ledger shows what the clerk carries
    bool HasMoney() const override { return false; }
    std::string AboutSave(const nlohmann::json& save) const override;
    void SetUp(GameContext& game, Rules& rules, DialogueLibrary& dialogues, std::vector<std::string>& errors) override;
    std::unique_ptr<GameScreen> MakeScreen(const std::string& name, std::shared_ptr<Util::Renderer> renderer, const Rules& rules,
                                           GameContext& game) override;
    // Every thing can be found, and the last train taken.
    std::vector<std::string> CheckStory(const Rules& rules, const StoryReach& reach) const override;

private:
    const LostProperty* m_Lost = nullptr;   // set by SetUp; owned by the GameContext
};
