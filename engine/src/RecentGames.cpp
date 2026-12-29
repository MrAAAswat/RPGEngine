#include "RecentGames.hpp"

#include "GameFile.hpp"
#include "SafeFile.hpp"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <mutex>
#include <thread>

namespace fs = std::filesystem;
using nlohmann::json;

struct RecentGames::Looks {
    std::mutex mutex;
    std::vector<RecentGame> found;
    bool done = false;
    unsigned changes = 0;   // m_Changes when it began
};

RecentGames::RecentGames(std::string file, bool look) : m_File(std::move(file)) { Show(Read(), look); }

bool RecentGames::CanBeListed(const std::string& folder) {
    try {
        return !json(folder).dump().empty();
    } catch (const json::exception&) {
        return false;
    }
}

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
        game.noFile = true;
        game.canMend = fs::is_directory(fs::u8path(resources + "/maps"), ec);
        return game;
    }
    std::vector<std::string> errors;
    const GameFile file = GameFile::Load(resources, errors);
    if (!file.title.empty()) game.title = file.title;
    game.saves = file.saves;
    if (!errors.empty()) {
        game.noFile = fs::file_size(fs::u8path(GameFile::PathIn(resources)), ec) == 0;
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

RecentGames::List RecentGames::Read() {
    m_Bytes.clear();
    List list;
    if (!SafeFile::Read(m_File, m_Bytes)) return list;
    const json file = json::parse(m_Bytes, nullptr, false);
    const bool good = file.is_object() && file.contains("games") && file["games"].is_array();
    if (!good) {   // kept, then begun again
        m_Broken = true;
        for (int n = 1;; ++n) {
            std::string kept, error;
            const std::string copy = m_File + ".broken" + (n > 1 ? std::to_string(n) : "");
            if (SafeFile::Read(copy, kept) && kept != m_Bytes) continue;   // an older one
            if (kept != m_Bytes && SafeFile::Replace(copy, "", m_Bytes, error) != SafeFile::Result::DONE)
                m_Bytes.clear();   // not kept, so Change won't write over the only one
            break;
        }
        return list;
    }
    const auto folders = [](const json& from) {
        std::vector<std::string> read;
        if (from.is_array())
            for (const auto& folder : from)
                if (folder.is_string() && !folder.get<std::string>().empty()) read.push_back(folder.get<std::string>());
        return read;
    };
    list.games = folders(file["games"]);
    list.joined = folders(file.value("joined", json()));
    // One the file doesn't say it of (an older Studio's): the last opened came last.
    for (auto it = list.games.rbegin(); it != list.games.rend(); ++it)
        if (std::find(list.joined.begin(), list.joined.end(), *it) == list.joined.end()) list.joined.push_back(*it);
    return list;
}

std::string RecentGames::Change(const std::function<void(List&)>& change) {
    std::string error;
    List list;
    for (int tries = 0; tries < 5; ++tries) {
        list = Read();
        change(list);
        const auto result = SafeFile::Replace(m_File, m_Bytes, json{{"games", list.games}, {"joined", list.joined}}.dump(2) + "\n", error);
        if (result != SafeFile::Result::CHANGED) {
            Show(list, true);   // shown, also if it couldn't be saved
            if (result == SafeFile::Result::DONE) return "";
            return "the list of games couldn't be saved" + (error.empty() ? "" : ": " + error);
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(10));   // another Studio wrote just now
    }
    Show(list, true);
    return "the list of games couldn't be saved: another program keeps changing " + m_File;
}

void RecentGames::Show(const List& list, bool look) {
    std::vector<RecentGame> games;
    for (const auto& folder : list.games) {
        const auto known = std::find_if(m_Games.begin(), m_Games.end(), [&](const RecentGame& g) { return g.folder == folder; });
        if (known != m_Games.end()) {
            games.push_back(*known);
        } else if (look) {
            games.push_back(Look(folder));
        } else {
            games.emplace_back();
            games.back().folder = folder;
            games.back().title = fs::u8path(folder).filename().u8string();
        }
    }
    m_Games = std::move(games);
    m_Joined = list.joined;
    ++m_Changes;
}

void RecentGames::Refresh() {
    m_Games.clear();
    Show(Read(), true);
}

void RecentGames::Renew(const std::string& folder) {
    for (auto& game : m_Games)
        if (game.folder == folder) game = Look(folder);
    ++m_Changes;
}

void RecentGames::LookLater() {
    if (m_Looking) return;   // Poll begins again if the list changed meanwhile
    Show(Read(), false);
    m_Looking = std::make_shared<Looks>();
    m_Looking->changes = m_Changes;
    std::vector<std::string> folders;
    for (const auto& game : m_Games) folders.push_back(game.folder);
    // Not waited for when the Studio closes: it only reads.
    std::thread([looks = m_Looking, folders = std::move(folders)] {
        for (const auto& folder : folders) {
            RecentGame game = Look(folder);
            const std::lock_guard<std::mutex> lock(looks->mutex);
            looks->found.push_back(std::move(game));
        }
        const std::lock_guard<std::mutex> lock(looks->mutex);
        looks->done = true;
    }).detach();
}

bool RecentGames::Poll() {
    if (!m_Looking) return false;
    std::vector<RecentGame> found;
    bool done = false;
    {
        const std::lock_guard<std::mutex> lock(m_Looking->mutex);
        found.swap(m_Looking->found);
        done = m_Looking->done;
    }
    const bool old = m_Looking->changes != m_Changes;
    bool changed = false;
    for (auto& game : found)
        for (auto& shown : m_Games)
            if (!old && shown.folder == game.folder) {
                shown = game;
                changed = true;
            }
    if (done) {
        m_Looking.reset();
        if (old) LookLater();
        changed = true;
    }
    return changed;
}

std::string RecentGames::Add(const std::string& folder) {
    // A game that couldn't be found isn't asked again whether it is this one: its drive may be slow to say no.
    const auto same = [&](const std::string& other) {
        const auto known = std::find_if(m_Games.begin(), m_Games.end(), [&](const RecentGame& g) { return g.folder == other; });
        const bool gone = known != m_Games.end() && !known->problem.empty() && !known->canMend;
        return other == folder || (!gone && Same(other, folder));
    };
    const std::string error = Change([&](List& list) {
        list.games.erase(std::remove_if(list.games.begin(), list.games.end(), same), list.games.end());
        list.games.insert(list.games.begin(), folder);
        const auto before = std::find_if(list.joined.begin(), list.joined.end(), same);
        if (before != list.joined.end()) *before = folder;   // perhaps written another way
        else list.joined.push_back(folder);
    });
    Renew(folder);
    return error;
}

std::string RecentGames::Remove(const std::string& folder) {
    return Change([&](List& list) {
        for (auto* folders : {&list.games, &list.joined}) folders->erase(std::remove(folders->begin(), folders->end(), folder), folders->end());
    });
}

RecentGame RecentGames::Find(const std::string& folder) const {
    for (const auto& game : m_Games)
        if (game.folder == folder) return game;
    return Look(folder);
}

std::string RecentGames::SharesSaves(const std::string& folder) const {
    const std::string saves = Find(folder).saves;
    if (saves.empty()) return "";
    for (const auto& earlier : m_Joined) {
        if (earlier == folder) break;
        for (const auto& game : m_Games)
            if (game.folder == earlier && game.saves == saves) return earlier;
    }
    return "";
}
