#pragma once
// The detective game: what it adds to the engine (GameDefinition).
#include "GameDefinition.hpp"

class Casebook;
class CaseFile;

class DetectiveGame : public GameDefinition {
public:
    std::string Title() const override { return "The Finals"; }
    std::string SaveFolder() const override { return "RPGEngine"; }
    StartPosition Start() const override { return {"PlayerHouse2F", 3, 5}; }
    std::vector<ScreenInfo> Screens() const override { return {{"notebook", "NOTEBOOK"}, {"accusation", ""}}; }
    void SetUp(GameContext& game, Rules& rules, DialogueLibrary& dialogues, std::vector<std::string>& errors) override;
    std::unique_ptr<GameScreen> MakeScreen(const std::string& name, std::shared_ptr<Util::Renderer> renderer,
                                           const Rules& rules, GameContext& game) override;
    std::vector<std::pair<std::string, nlohmann::json>> Schemas() const override;
    // Every clue can be found, and the culprit accused and proved.
    std::vector<std::string> CheckStory(const Rules& rules, const StoryReach& reach) const override;
    void AddStoryUses(const Rules& rules, StoryIndex& index, const std::string& root) const override;

private:
    const Casebook* m_Casebook = nullptr;   // set by SetUp; owned by the GameContext
    const CaseFile* m_Case = nullptr;
    nlohmann::json m_Suspects;              // as written in case.json
};
