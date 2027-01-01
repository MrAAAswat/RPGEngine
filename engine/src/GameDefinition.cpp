#include "GameDefinition.hpp"

#include "ResourcePaths.hpp"
#include "Endings.hpp"
#include "Story.hpp"

#include <filesystem>
#include <fstream>

nlohmann::json LoadDataFile(const std::string& name, std::vector<std::string>& errors) {
    std::ifstream file(std::filesystem::u8path(ResourcePath("/data/" + name)));
    if (!file.is_open()) {
        errors.push_back(name + ": missing");
        return nlohmann::json::value_t::discarded;
    }
    try {
        return nlohmann::json::parse(file);
    } catch (const nlohmann::json::exception& e) {
        errors.push_back(name + ": not valid JSON: " + e.what());
        return nlohmann::json::value_t::discarded;
    }
}

nlohmann::json LoadOwnDataFile(const std::string& name, std::vector<std::string>& errors) {
    const auto path = std::filesystem::u8path(ResourcePaths::Root() + "/data/" + name);
    std::error_code ec;
    if (!std::filesystem::exists(path, ec)) return nullptr;
    std::ifstream file(path);
    if (!file.is_open()) {
        errors.push_back(name + ": can't be read");
        return nullptr;
    }
    try {
        const nlohmann::json content = nlohmann::json::parse(file);
        if (content.is_null()) errors.push_back(name + ": expected an object, got null");
        return content;
    } catch (const nlohmann::json::exception& e) {
        errors.push_back(name + ": not valid JSON: " + e.what());
        return nullptr;
    }
}

std::string GameDefinition::AboutSave(const nlohmann::json& save) const {
    const size_t items = save.contains("inventory") && save["inventory"].is_object() ? save["inventory"].size() : 0;
    const std::string bag = items == 0 ? "Nothing in the bag." : std::to_string(items) + (items == 1 ? " thing" : " things") + " in the bag.";
    return HasMoney() ? "Money: " + std::to_string(save.value("money", 0)) + ". " + bag : bag;
}

void SetUpGame(GameDefinition& definition, GameContext& game, Rules& rules, DialogueLibrary& dialogues, ActionScreen& screen,
               std::vector<std::string>& errors) {
    const nlohmann::json dialogueFile = LoadDataFile("dialogues.json", errors);
    dialogues.ReadIds(dialogueFile);   // before anything that can name one is parsed
    const nlohmann::json storyFile = LoadOwnDataFile("story.json", errors);
    Story& story = game.AddModule(std::make_unique<Story>());
    story.ReadIds(storyFile);   // the same for situations and endings
    RegisterEngineRules(rules, screen);
    RegisterDialogueRules(rules, dialogues, screen);
    RegisterStoryRules(rules, story);
    RegisterEndingRules(rules, story, screen);
    std::vector<std::string> screens;
    for (const auto& s : definition.Screens()) screens.push_back(s.name);
    RegisterScreenRules(rules, screen, screens);
    definition.SetUp(game, rules, dialogues, errors);
    if (!dialogueFile.is_discarded()) dialogues.Define(dialogueFile, rules, errors);
    story.Define(storyFile, rules, errors);   // after the game's kinds: a situation's "when" may use them
}
