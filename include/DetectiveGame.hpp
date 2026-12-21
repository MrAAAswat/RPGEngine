#pragma once
// The detective game: what it adds to the engine (GameDefinition).
#include "GameDefinition.hpp"

class DetectiveGame : public GameDefinition {
public:
    StartPosition Start() const override { return {"PlayerHouse2F", 3, 5}; }
    std::vector<ScreenInfo> Screens() const override { return {{"notebook", "NOTEBOOK"}, {"accusation", ""}}; }
    void SetUp(GameContext& game, Rules& rules, DialogueLibrary& dialogues, std::vector<std::string>& errors) override;
    std::unique_ptr<GameScreen> MakeScreen(const std::string& name, std::shared_ptr<Util::Renderer> renderer,
                                           const Rules& rules, GameContext& game) override;
    std::vector<std::pair<std::string, nlohmann::json>> Schemas() const override;
};
