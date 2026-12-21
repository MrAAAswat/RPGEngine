#include "DetectiveGame.hpp"

#include "Casebook.hpp"
#include "NotebookScreen.hpp"

std::unique_ptr<GameDefinition> MakeGame() { return std::make_unique<DetectiveGame>(); }

void DetectiveGame::SetUp(GameContext& game, Rules& rules, DialogueLibrary& dialogues, std::vector<std::string>& errors) {
    auto& casebook = game.AddModule(std::make_unique<Casebook>());
    casebook.Define(LoadDataFile("clues.json", errors), errors);
    RegisterCasebookRules(rules, casebook);

    Presentables clues;
    clues.prompt = "Show a clue.";
    clues.list = [&casebook](const GameContext&) {
        std::vector<std::pair<std::string, std::string>> list;
        for (const auto& id : casebook.Clues()) list.emplace_back(id, casebook.Info(id).name);
        return list;
    };
    clues.exists = [&casebook](const std::string& id) { return casebook.Known(id); };
    dialogues.SetPresentables(std::move(clues));
}

std::unique_ptr<GameScreen> DetectiveGame::MakeScreen(const std::string& name, std::shared_ptr<Util::Renderer> renderer,
                                                      GameContext& game) {
    if (name == "notebook") return std::make_unique<NotebookScreen>(renderer, *game.GetModule<Casebook>());
    return nullptr;
}

std::vector<std::pair<std::string, nlohmann::json>> DetectiveGame::Schemas() const {
    return {{"clues", nlohmann::json::parse(R"({
      "$schema": "http://json-schema.org/draft-07/schema#",
      "title": "clues.json", "type": "object", "required": ["clues"],
      "properties": {
        "$schema": {"type": "string"},
        "clues": {"type": "array", "items": {
          "type": "object", "required": ["id", "name", "description"], "additionalProperties": false,
          "properties": {
            "id": {"type": "string", "description": "What add_clue and has_clue name"},
            "name": {"type": "string", "description": "In the notebook's list; keep it under 34 characters"},
            "description": {"type": "string", "description": "What the detective wrote down"}}}}}})")}};
}
