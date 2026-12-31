// The game that data/game.json describes: any game made without C++.
#include "GameDefinition.hpp"
#include "GameFile.hpp"
#include "ResourcePaths.hpp"

namespace {

class DataGame : public GameDefinition {
public:
    DataGame() : m_File(GameFile::Load(ResourcePaths::Root(), m_Errors)) {}

    std::string Title() const override { return m_File.title.empty() ? "Untitled" : m_File.title; }
    std::string SaveFolder() const override { return m_File.saves.empty() ? "rpgengine-untitled" : m_File.saves; }
    StartPosition Start() const override { return m_File.start; }
    bool HasBag() const override { return m_File.bag; }
    bool HasMoney() const override { return m_File.money; }
    float PlayerOffsetY() const override { return m_File.playerOffsetY; }

    // No modules, no rules and no screens of its own.
    void SetUp(GameContext&, Rules&, DialogueLibrary&, std::vector<std::string>& errors) override {
        errors.insert(errors.end(), m_Errors.begin(), m_Errors.end());
    }
    std::unique_ptr<GameScreen> MakeScreen(const std::string&, std::shared_ptr<Util::Renderer>, const Rules&, GameContext&) override {
        return nullptr;
    }

private:
    std::vector<std::string> m_Errors;   // before m_File, which fills it
    GameFile m_File;
};

}  // namespace

std::unique_ptr<GameDefinition> MakeGame() { return std::make_unique<DataGame>(); }
