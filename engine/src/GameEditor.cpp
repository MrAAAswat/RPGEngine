#include "GameEditor.hpp"

#include "JsonEdit.hpp"

#include <algorithm>

using nlohmann::json;
using nlohmann::ordered_json;

namespace GameEditor {

namespace {

constexpr const char* SPACES = " \t\r\n";

// Sets `key` of the object at `object`, unless it has that value; `result` holds the text so far.
void Set(Result& result, const std::string& object, const std::string& key, const ordered_json& value) {
    if (!result.error.empty()) return;
    const json file = json::parse(result.text);
    const json& at = file[json::json_pointer(object)];
    if (at.contains(key) && at[key] == json::parse(value.dump())) return;
    std::string out;
    if (JsonEdit::SetMember(result.text, object, key, value, out, result.error)) result.text = out;
}

}  // namespace

std::string WhyBroken(const std::string& text) {
    const json file = json::parse(text, nullptr, false);
    if (file.is_discarded()) return "game.json can't be read now (it isn't whole JSON); mend it first";
    return file.is_object() ? "" : "game.json must be an object; mend it first";
}

std::string TitleProblem(const std::string& title) {
    return title.find_first_not_of(SPACES) == std::string::npos ? "the game needs a title" : "";
}

Result WithStart(const std::string& text, const StartPosition& start) {
    Result result{text, WhyBroken(text)};
    if (!result.error.empty()) return result;
    const json file = json::parse(text);
    if (!file.contains("start") || !file["start"].is_object()) {
        Set(result, "", "start", {{"map", start.map}, {"x", start.x}, {"y", start.y}});
        return result;
    }
    Set(result, "/start", "map", start.map);
    Set(result, "/start", "x", start.x);
    Set(result, "/start", "y", start.y);
    return result;
}

Result WithTitle(const std::string& text, const std::string& title) {
    Result result{text, WhyBroken(text)};
    if (result.error.empty()) result.error = TitleProblem(title);
    if (!result.error.empty()) return result;
    const json file = json::parse(text);
    if (file.contains("title") && file["title"] == title) return result;   // also with spaces around it
    const size_t from = title.find_first_not_of(SPACES);
    Set(result, "", "title", title.substr(from, title.find_last_not_of(SPACES) + 1 - from));
    return result;
}

Result WithMenu(const std::string& text, bool bag, bool money) {
    Result result{text, WhyBroken(text)};
    if (!result.error.empty()) return result;
    const json file = json::parse(text);
    const GameFile without;   // what the game takes for a field that isn't there
    if (file.contains("bag") || bag != without.bag) Set(result, "", "bag", bag);
    if (file.contains("money") || money != without.money) Set(result, "", "money", money);
    return result;
}

Result WithChange(const std::string& text, const Change& change) {
    Result result{text, WhyBroken(text)};
    if (result.error.empty() && change.title) result = WithTitle(text, *change.title);
    if (!result.error.empty()) return result;
    std::vector<std::string> ignored;
    const GameFile now = GameFile::Parse(json::parse(result.text), ignored);
    return WithMenu(result.text, change.bag.value_or(now.bag), change.money.value_or(now.money));
}

std::string InWords(const Change& change) {
    std::string words;
    const auto add = [&](const std::string& part) { words += (words.empty() ? "" : ", ") + part; };
    if (change.title) add("the game is called \"" + *change.title + "\"");
    if (change.bag) add(*change.bag ? "the start menu has a bag" : "the start menu has no bag");
    if (change.money) add(*change.money ? "the start menu shows money" : "the start menu shows no money");
    return words;
}

std::string MapToOpen(const StartPosition& start, const std::vector<std::string>& maps) {
    if (std::find(maps.begin(), maps.end(), start.map) != maps.end()) return start.map;
    for (const auto& map : maps)
        if (map.rfind("GENERATED_", 0) != 0) return map;   // (those are made when the player goes in)
    return "";
}

}  // namespace GameEditor
