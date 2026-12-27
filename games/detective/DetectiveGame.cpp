#include "DetectiveGame.hpp"

#include "AccusationScreen.hpp"
#include "Casebook.hpp"
#include "CaseFile.hpp"
#include "Fields.hpp"
#include "NotebookScreen.hpp"
#include "StoryIndex.hpp"

#include <filesystem>
#include <fstream>

std::unique_ptr<GameDefinition> MakeGame() { return std::make_unique<DetectiveGame>(); }

void DetectiveGame::SetUp(GameContext& game, Rules& rules, DialogueLibrary& dialogues, std::vector<std::string>& errors) {
    auto& casebook = game.AddModule(std::make_unique<Casebook>());
    casebook.Define(LoadDataFile("clues.json", errors), errors);
    RegisterCasebookRules(rules, casebook);
    auto& caseFile = game.AddModule(std::make_unique<CaseFile>());
    RegisterCaseRules(rules, caseFile);
    if (const auto file = LoadDataFile("case.json", errors); !file.is_discarded()) {
        caseFile.Define(ParseCase(file, rules, casebook, errors));
        m_Suspects = file.is_object() ? file.value("suspects", nlohmann::json()) : nlohmann::json();
    }
    m_Casebook = &casebook;
    m_Case = &caseFile;

    Presentables clues;
    clues.topic = "clue";
    clues.prompt = "Show a clue.";
    clues.list = [&casebook](const GameContext&) {
        std::vector<std::pair<std::string, std::string>> list;
        for (const auto& id : casebook.Clues()) list.emplace_back(id, casebook.Info(id).name);
        return list;
    };
    clues.exists = [&casebook](const std::string& id) { return casebook.Known(id); };
    dialogues.SetPresentables(std::move(clues));
}

std::vector<std::string> DetectiveGame::CheckStory(const Rules& rules, const StoryReach& reach) const {
    std::vector<std::string> problems;
    for (const auto& clue : m_Casebook->All())
        if (!reach.Got("clue", clue.id)) problems.push_back("clues.json: clue \"" + clue.id + "\": the player can never get it");
    const CaseDefinition& c = m_Case->Definition();
    const auto unsolvable = [&](const std::string& why) { problems.push_back("case.json: the case can't be solved: " + why); };
    if (!reach.Got("screen", "accusation")) unsolvable("nothing opens the screen \"accusation\"");
    for (const auto& suspect : m_Suspects)
        if (suspect.is_object() && Fields(suspect).Text("id", "") == c.culprit && suspect.contains("if") && !reach.Possible(suspect["if"], rules))
            unsolvable("the culprit \"" + c.culprit + "\" can never be accused");
    for (const auto& clue : c.proof)
        if (!reach.Got("clue", clue)) unsolvable("the player can never get the proof \"" + clue + "\"");
    return problems;
}

// case.json: who can be accused (each suspect's "if") and the proof.
void DetectiveGame::AddStoryUses(const Rules& rules, StoryIndex& index, const std::string& root) const {
    // case.json as it is in `root` now (an editor's folder may have changed since the game read it).
    std::ifstream in(std::filesystem::u8path(root + "/data/case.json"), std::ios::binary);
    const nlohmann::json caseFile = in ? nlohmann::json::parse(in, nullptr, false) : nlohmann::json();
    if (!caseFile.is_object()) return;
    const StoryRef file{"data", "case.json", ""};
    const nlohmann::json suspects = caseFile.value("suspects", nlohmann::json::array());
    for (size_t i = 0; suspects.is_array() && i < suspects.size(); ++i) {
        const StoryRef suspect = file.Child("suspects").Child(i);
        const std::string id = Fields(suspects[i]).Text("id", "");
        if (id.empty()) index.AddBroken("case.json", "suspects[" + std::to_string(i) + "]", {}, suspects[i]);
        if (id.empty() || !suspects[i].contains("if")) continue;
        std::vector<std::string> errors;
        rules.ParseConditions(suspects[i]["if"], "", errors);
        if (!errors.empty()) index.AddBroken("case.json", "suspect \"" + id + "\"", suspect, suspects[i]);
        index.Walk(suspects[i]["if"], suspect.Child("if"), "case.json suspect \"" + id + "\" if");
    }
    const nlohmann::json proof = caseFile.value("proof", nlohmann::json::array());
    for (size_t i = 0; proof.is_array() && i < proof.size(); ++i)
        if (proof[i].is_string())
            index.Add("clue", proof[i].get<std::string>(), StoryIndex::Use::READS, file.Child("proof").Child(i),
                      "case.json proof");
}

std::unique_ptr<GameScreen> DetectiveGame::MakeScreen(const std::string& name, std::shared_ptr<Util::Renderer> renderer,
                                                      const Rules& rules, GameContext& game) {
    Casebook& casebook = *game.GetModule<Casebook>();
    CaseFile& caseFile = *game.GetModule<CaseFile>();
    if (name == "notebook") return std::make_unique<NotebookScreen>(renderer, casebook, caseFile, rules, game);
    if (name == "accusation") return std::make_unique<AccusationScreen>(renderer, caseFile, casebook, rules, game);
    return nullptr;
}

std::vector<std::pair<std::string, nlohmann::json>> DetectiveGame::Schemas() const {
    const auto clues = nlohmann::json::parse(R"({
      "$schema": "http://json-schema.org/draft-07/schema#",
      "title": "clues.json", "type": "object", "required": ["clues"],
      "properties": {
        "$schema": {"type": "string"},
        "clues": {"type": "array", "items": {
          "type": "object", "required": ["id", "name", "description"], "additionalProperties": false,
          "properties": {
            "id": {"type": "string", "description": "What add_clue and has_clue name"},
            "name": {"type": "string", "description": "In the notebook's list; keep it under 34 characters"},
            "description": {"type": "string", "description": "What the detective wrote down"}}}}}})");
    const auto caseFile = nlohmann::json::parse(R"JSON({
      "$schema": "http://json-schema.org/draft-07/schema#",
      "title": "case.json", "type": "object", "additionalProperties": false,
      "required": ["title", "suspects", "culprit", "proof", "endings"],
      "properties": {
        "$schema": {"type": "string"},
        "title": {"type": "string"},
        "suspects": {"type": "array", "items": {
          "type": "object", "required": ["id", "name", "description"], "additionalProperties": false,
          "properties": {
            "id": {"type": "string"}, "name": {"type": "string"}, "description": {"type": "string"},
            "if": {"description": "Conditions, as in triggers.json: can be accused only while they hold"}}}},
        "culprit": {"type": "string", "description": "The id of a suspect"},
        "proof": {"type": "array", "items": {"type": "string"}, "description": "Clue ids that all have to be shown"},
        "maxClues": {"type": "integer", "minimum": 1, "description": "How many clues can be shown (3)"},
        "endings": {
          "type": "object", "required": ["solved", "weak", "wrong"], "additionalProperties": false,
          "description": "solved: the culprit, proved. weak: the culprit, not proved. wrong: someone else",
          "properties": {"solved": {"$ref": "#/definitions/ending"}, "weak": {"$ref": "#/definitions/ending"}, "wrong": {"$ref": "#/definitions/ending"}}}},
      "definitions": {"ending": {
        "type": "object", "required": ["title", "lines"], "additionalProperties": false,
        "properties": {
          "title": {"type": "string"}, "lines": {"type": "array", "items": {"type": "string"}},
          "goOn": {"type": "boolean", "description": "true: back into the game; otherwise the game is over"}}}}})JSON");
    return {{"clues", clues}, {"case", caseFile}};
}
