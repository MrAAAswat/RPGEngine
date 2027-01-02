#include "GameMend.hpp"

#include "EditJournal.hpp"
#include "GameFile.hpp"
#include "JsonEdit.hpp"
#include "MapChecks.hpp"
#include "SafeFile.hpp"

#include <algorithm>
#include <filesystem>

namespace fs = std::filesystem;

namespace GameMend {

namespace {

// `maps` keeps the maps it has read: a big one has many cells to try.
bool CanStart(MapChecks::MapSet& maps, const StartPosition& at) {
    maps.SetStart(at);
    return maps.Exists(at.map) && maps.Get(at.map).sound && MapChecks::StartErrors(maps).empty();
}

StartPosition NearTheMiddle(MapChecks::MapSet& maps, const std::string& map) {
    if (!maps.Exists(map) || !maps.Get(map).sound) return {};
    const auto& cells = maps.Get(map).ground.cells;
    const int h = static_cast<int>(cells.size()), w = static_cast<int>(cells[0].size());
    std::vector<StartPosition> all;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) all.push_back({map, x, y});
    const auto away = [&](const StartPosition& p) { return std::abs(2 * p.x - w + 1) + std::abs(2 * p.y - h + 1); };
    std::stable_sort(all.begin(), all.end(), [&](const auto& a, const auto& b) { return away(a) < away(b); });
    for (const auto& at : all)
        if (CanStart(maps, at)) return at;
    return {};
}

std::string Keep(const std::string& folder, const std::string& text) {
    std::string where;
    if (text.empty() || EditJournal::KeepCopy(folder + "/mapview/backup", "game", ".json", text, where)) return "";
    return "nothing was changed: the old game.json couldn't be copied to mapview/backup";
}

std::string Put(const std::string& folder, const std::string& before, const std::string& after) {
    if (const std::string error = Keep(folder, before); !error.empty()) return error;
    std::string error;
    switch (SafeFile::Replace(GameFile::PathIn(folder + "/Resources"), before, after, error)) {
    case SafeFile::Result::DONE: return "";
    case SafeFile::Result::CHANGED: return "nothing was changed: another program has just changed game.json; try again";
    case SafeFile::Result::FAILED: break;
    }
    return "nothing was changed: " + error;
}

}  // namespace

StartPosition Place(const std::string& resources, const StartPosition& wanted) {
    std::vector<std::string> ignored;
    const MapCatalog catalog = MapCatalog::Load(resources, ignored);
    MapChecks::MapSet maps(catalog, {});
    if (CanStart(maps, wanted)) return wanted;
    if (const StartPosition at = NearTheMiddle(maps, wanted.map); !at.map.empty()) return at;
    for (const auto& map : maps.Names())
        if (const StartPosition at = NearTheMiddle(maps, map); !at.map.empty()) return at;
    return {};
}

std::string Mend(const std::string& folder, const std::string& newSaves) {
    const std::string resources = folder + "/Resources";
    std::string before;
    if (GameFile::Exists(resources) && !SafeFile::Read(GameFile::PathIn(resources), before)) return "game.json can't be read";
    std::vector<std::string> ignored;
    GameFile game = GameFile::Parse(nlohmann::json::parse(before, nullptr, false), ignored);
    if (game.title.find_first_not_of(" \t\r\n") == std::string::npos) game.title = fs::u8path(folder).filename().u8string();
    if (game.saves.empty()) game.saves = newSaves;
    game.start = Place(resources, game.start);
    if (game.start.map.empty()) return "it has no map a new game could start on";
    nlohmann::ordered_json file = {{"title", game.title},
                                         {"saves", game.saves},
                                         {"start", {{"map", game.start.map}, {"x", game.start.x}, {"y", game.start.y}}},
                                         {"bag", game.bag},
                                         {"money", game.money}};
    if (game.playerOffsetY != GameFile().playerOffsetY) file["playerOffsetY"] = game.playerOffsetY;
    return Put(folder, before, file.dump(2) + "\n");
}

std::string OwnSaves(const std::string& folder, const std::string& newSaves) {
    std::string before;
    if (!SafeFile::Read(GameFile::PathIn(folder + "/Resources"), before)) return "game.json can't be read";
    std::string after, error;
    if (!JsonEdit::SetMember(before, "", "saves", newSaves, after, error)) return "nothing was changed: " + error;
    return Put(folder, before, after);
}

}  // namespace GameMend
