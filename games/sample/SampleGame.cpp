// The smallest game on this engine. Everything else is in games/sample/Resources.
#include "GameDefinition.hpp"

namespace {

class SampleGame : public GameDefinition {
public:
    std::string Title() const override { return "Two Rooms"; }
    std::string SaveFolder() const override { return "RPGEngineSample"; }
    StartPosition Start() const override { return {"Kitchen", 2, 3}; }

    // No modules, no rules and no screens of its own.
    void SetUp(GameContext&, Rules&, DialogueLibrary&, std::vector<std::string>&) override {}
    std::unique_ptr<GameScreen> MakeScreen(const std::string&, std::shared_ptr<Util::Renderer>, const Rules&, GameContext&) override {
        return nullptr;
    }
};

}  // namespace

std::unique_ptr<GameDefinition> MakeGame() { return std::make_unique<SampleGame>(); }
