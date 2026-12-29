#include "RecentGames.hpp"

#include "GameFile.hpp"
#include "SafeFile.hpp"

#include <algorithm>
#include <filesystem>

namespace fs = std::filesystem;
using nlohmann::json;

RecentGames::RecentGames(std::string file) : m_File(std::move(file)) { Refresh(); }

bool RecentGames::Same(const std::string& a, const std::string& b) {
    if (a == b) return true;
    std::error_code ec;
    return fs::equivalent(fs::u8path(a), fs::u8path(b), ec) && !ec;   // also C:\x and c:/X
}

RecentGame RecentGames::Look(const std::string& folder) {
    RecentGame game;
    game.folder = folder;
    game.title = fs::u8path(folder).filename().u8string();
    std::error_code ec;
    if (!fs::is_directory(fs::u8path(folder), ec)) {
        game.problem = "can't be found: it was moved or renamed, or its drive isn't there";
        return game;
    }
    const std::string resources = folder + "/Resources";
    if (!GameFile::Exists(resources)) {
        game.problem = "can't be opened: its file game.json is missing";
        game.canMend = fs::is_directory(fs::u8path(resources + "/maps"), ec);
        return game;
    }
    std::vector<std::string> errors;
    const GameFile file = GameFile::Load(resources, errors);
    if (!file.title.empty()) game.title = file.title;
    game.saves = file.saves;
    if (!errors.empty()) {
        // "game.json: not valid JSON: [...] at line 3, ..." is for whoever types JSON.
        const std::string& error = errors[0];
        const size_t line = error.find("not valid JSON") == std::string::npos ? std::string::npos : error.find("at line ");
        if (line != std::string::npos)
            game.problem = "can't be opened: its file game.json is damaged (" + error.substr(line + 3, error.find(',', line) - line - 3) + ")";
        else
            game.problem = "can't be opened: a mistake in its file " + error;
        game.canMend = true;
    }
    return game;
}

std::vector<std::string> RecentGames::Read() {
    m_Bytes.clear();
    std::vector<std::string> folders;
    if (!SafeFile::Read(m_File, m_Bytes)) return folders;
    const json file = json::parse(m_Bytes, nullptr, false);
    const bool good = file.is_object() && file.contains("games") && file["games"].is_array();
    if (!good) {   // kept, then begun again
        std::error_code ec;
        fs::copy_file(fs::u8path(m_File), fs::u8path(m_File + ".broken"), fs::copy_options::overwrite_existing, ec);
        return folders;
    }
    for (const auto& folder : file["games"])
        if (folder.is_string() && !folder.get<std::string>().empty()) folders.push_back(folder.get<std::string>());
    return folders;
}

std::string RecentGames::Write(const std::vector<std::string>& folders) {
    const std::string bytes = json{{"games", folders}}.dump(2) + "\n";
    std::string error;
    const auto result = SafeFile::Replace(m_File, m_Bytes, bytes, error);
    if (result == SafeFile::Result::DONE) return "";
    return "the list of games couldn't be saved" + (error.empty() ? "" : ": " + error);
}

void RecentGames::Refresh() {
    m_Games.clear();
    for (const auto& folder : Read()) m_Games.push_back(Look(folder));
}

std::string RecentGames::Add(const std::string& folder) {
    std::vector<std::string> folders = Read();
    folders.erase(std::remove_if(folders.begin(), folders.end(), [&](const std::string& f) { return Same(f, folder); }), folders.end());
    folders.insert(folders.begin(), folder);
    const std::string error = Write(folders);
    m_Games.clear();
    for (const auto& f : folders) m_Games.push_back(Look(f));   // shown, also if it couldn't be saved
    return error;
}

std::string RecentGames::Remove(const std::string& folder) {
    std::vector<std::string> folders = Read();
    folders.erase(std::remove(folders.begin(), folders.end(), folder), folders.end());
    const std::string error = Write(folders);
    Refresh();
    return error;
}

std::string RecentGames::SharesSaves(const std::string& folder) const {
    const std::string saves = Look(folder).saves;
    for (const auto& game : m_Games)
        if (!saves.empty() && game.saves == saves && !Same(game.folder, folder)) return game.folder;
    return "";
}
