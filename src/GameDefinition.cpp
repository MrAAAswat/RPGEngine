#include "GameDefinition.hpp"

#include "ResourcePaths.hpp"

#include <filesystem>
#include <fstream>

nlohmann::json LoadDataFile(const std::string& name, std::vector<std::string>& errors) {
    std::ifstream file(std::filesystem::u8path(ResourcePath("/data/" + name)));
    if (!file.is_open()) {
        errors.push_back(name + ": missing");
        return nullptr;
    }
    try {
        return nlohmann::json::parse(file);
    } catch (const nlohmann::json::exception& e) {
        errors.push_back(name + ": not valid JSON: " + e.what());
        return nullptr;
    }
}

void SetUpGame(GameDefinition& definition, GameContext& game, Rules& rules, DialogueLibrary& dialogues, ActionScreen& screen,
               std::vector<std::string>& errors) {
    const nlohmann::json dialogueFile = LoadDataFile("dialogues.json", errors);
    dialogues.ReadIds(dialogueFile);   // before anything that can name one is parsed
    RegisterEngineRules(rules, screen);
    RegisterDialogueRules(rules, dialogues, screen);
    std::vector<std::string> screens;
    for (const auto& s : definition.Screens()) screens.push_back(s.name);
    RegisterScreenRules(rules, screen, screens);
    definition.SetUp(game, rules, dialogues, errors);
    if (!dialogueFile.is_null()) dialogues.Define(dialogueFile, rules, errors);
}
