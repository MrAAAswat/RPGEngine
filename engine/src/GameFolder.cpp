#include "GameFolder.hpp"

#include "GameFile.hpp"
#include "JsonEdit.hpp"
#include "Links.hpp"
#include "SafeFile.hpp"

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <thread>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <shlobj.h>
#endif

namespace fs = std::filesystem;

namespace GameFolder {

namespace {

// Four of a-z and 0-9.
std::string FourLetters(unsigned random) {
    std::string out;
    for (int i = 0; i < 4; ++i, random /= 36) out += "0123456789abcdefghijklmnopqrstuvwxyz"[random % 36];
    return out;
}

fs::path Clean(const std::string& folder) {
    fs::path path = fs::u8path(folder).lexically_normal();
    return path.has_filename() ? path : path.parent_path();   // "games/New/"
}

std::string Said(const fs::path& path) { return path.generic_u8string(); }

bool Exists(const fs::path& path) {   // also a link that leads nowhere
    std::error_code ec;
    return Links::IsLink(path) || fs::exists(fs::symlink_status(path, ec));
}

#ifdef _WIN32
// Why Windows can't have a folder there, where it would only say "The filename, directory name, or volume
// label syntax is incorrect" or "The system cannot find the path specified"; "" if it can.
std::string NotOnWindows(const fs::path& goal) {
    const std::string refused = "<>:\"/\\|?*";
    for (const fs::path& part : goal.relative_path()) {
        const std::string name = part.u8string();
        for (const char c : name) {
            const bool unseen = static_cast<unsigned char>(c) < 0x20;
            if (unseen) return "The name of a folder in " + Said(goal) + " has a character in it that can't be seen. Type the name again.";
            if (refused.find(c) != std::string::npos)
                return "A folder can't be called " + name + ": Windows allows none of < > : \" / \\ | ? * in a name.";
        }
    }
    const std::string drive = goal.root_name().u8string();
    std::error_code ec;
    if (drive.size() == 2 && drive[1] == ':' && !fs::exists(goal.root_path(), ec))
        return "There is no drive " + drive + " now. Choose a folder on another one.";
    return "";
}
#endif

// A new game is being filled in at `work`. Unless Keep is called it is taken away again, and
// so are the folders that had to be made for it.
class Unfinished {
public:
    ~Unfinished() {
        std::error_code ec;
        if (!m_Work.empty()) fs::remove_all(m_Work, ec);
        for (auto it = m_Made.rbegin(); it != m_Made.rend(); ++it) fs::remove(*it, ec);   // only while empty
    }
    // Makes `folder` and those above it that aren't there.
    bool MakeParents(const fs::path& folder, std::error_code& ec) {
        std::vector<fs::path> missing;
        for (fs::path at = folder; !at.empty() && !Exists(at) && at != at.parent_path(); at = at.parent_path()) missing.push_back(at);
        for (auto it = missing.rbegin(); it != missing.rend(); ++it) {
            if (fs::create_directory(*it, ec)) m_Made.push_back(*it);
            if (ec) return false;
        }
        return true;
    }
    bool Work(const fs::path& folder, std::error_code& ec) {
        if (!fs::create_directory(folder, ec)) return false;   // also one that is there already: not ours
        m_Work = folder;
        return true;
    }
    void Keep() { m_Made.clear(); }

private:
    fs::path m_Work;
    std::vector<fs::path> m_Made;   // the outermost first
};

// Every file but those whose name starts with a dot (.copied-by-build, .DS_Store). Returns what went wrong, or "".
std::string Copy(const fs::path& from, const fs::path& to) {
    std::error_code ec;
    fs::create_directory(to, ec);
    if (ec) return "can't make " + Said(to) + ": " + ec.message();
    fs::directory_iterator it(from, ec);
    for (; !ec && it != fs::directory_iterator(); it.increment(ec)) {
        const fs::path name = it->path().filename();
        if (name.u8string().rfind('.', 0) == 0) continue;
        std::error_code error;
        if (it->is_directory(error)) {
            if (const std::string wrong = Copy(it->path(), to / name); !wrong.empty()) return wrong;
        } else {
            fs::copy_file(it->path(), to / name, error);
            if (error) return "can't write " + Said(to / name) + ": " + error.message();
            fs::permissions(to / name, fs::perms::owner_write, fs::perm_options::add, error);   // the Studio's own may be read-only
        }
    }
    return ec ? "can't read " + Said(from) + ": " + ec.message() : "";
}

// The starter's game.json with the new game's title and saves; the rest of it as it is.
std::string Name(const std::string& resources, const std::string& title, const std::string& saves) {
    const std::string path = GameFile::PathIn(resources);
    std::string before, titled, named, error;
    if (!SafeFile::Read(path, before)) return "can't read " + path;
    if (!JsonEdit::SetMember(before, "", "title", title, titled, error) || !JsonEdit::SetMember(titled, "", "saves", saves, named, error))
        return "can't change game.json: " + error;
    if (SafeFile::Replace(path, before, named, error) != SafeFile::Result::DONE) return error.empty() ? "can't change game.json" : error;
    std::vector<std::string> errors;
    GameFile::Load(resources, errors);
    return errors.empty() ? "" : errors.front();
}

// On Windows a program that looks at new files (a virus scanner, a cloud folder) can hold them for a moment.
void Rename(const fs::path& from, const fs::path& to, std::error_code& ec) {
    for (int tries = 0; tries < 20; ++tries) {
        fs::rename(from, to, ec);
#ifdef _WIN32
        if (ec && Exists(from) && !Exists(to)) {
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
            continue;
        }
#endif
        return;
    }
}

}  // namespace

std::string NewSaves(const std::string& title, unsigned random) {
    constexpr size_t LONGEST = 55;   // and "-3f9a": 60
    std::string name;
    for (const char c : title) {
        const char lower = c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
        const bool plain = (lower >= 'a' && lower <= 'z') || (lower >= '0' && lower <= '9');
        if (plain) name += lower;
        else if (!name.empty() && name.back() != '-') name += '-';
        if (name.size() == LONGEST) break;
    }
    while (!name.empty() && name.back() == '-') name.pop_back();
    return (name.empty() ? "game" : name) + "-" + FourLetters(random);
}

std::string Problem(const std::string& folder, const std::string& title) {
    if (title.find_first_not_of(" \t\r\n") == std::string::npos) return "A game needs a title.";
    try {
        (void)nlohmann::json(title).dump();
    } catch (const nlohmann::json::exception&) {
        return "The title has letters that can't be read (they aren't UTF-8).";
    }
    if (folder.empty()) return "A game needs a folder.";
    std::error_code ec;
    const fs::path goal = fs::absolute(Clean(folder), ec);
#ifdef _WIN32
    if (const std::string wrong = NotOnWindows(goal); !wrong.empty()) return wrong;
    // Its files' paths must stay under 260, with room for what the editor keeps in mapview/.
    if (goal.wstring().size() > 160) return "The path " + Said(goal) + " is too long for Windows. Choose a shorter one.";
#endif
    fs::path there = goal, rest;   // the part of the path that is there, and what will be made in it
    while (!Exists(there) && there != there.parent_path()) {
        rest = rest.empty() ? there.filename() : there.filename() / rest;
        there = there.parent_path();
    }
    if (Links::LeadsNowhere(there)) return Said(there) + " is a link to a place that isn't there. Choose another folder.";
    if (!fs::exists(there, ec)) return "There is no " + Said(there) + " now. Choose another folder.";
    if (!fs::is_directory(there, ec))
        return Said(there) + (rest.empty() ? " is a file, not a folder." : " is a file, so there can't be a folder in it.");
    if (rest.empty()) {
        const bool empty = fs::is_empty(goal, ec);
        if (ec) return "Can't look into " + Said(goal) + ": " + ec.message() + ".";
        if (!empty) return Said(goal) + " isn't empty. A new game needs a folder of its own.";
    }
    // Where it would really be, whatever links lead there.
    for (fs::path at = Links::RealPath(there) / rest; at != at.parent_path();) {
        at = at.parent_path();
        // A game in a game would be checked, copied and exported with it.
        if (GameFile::Exists(Said(at)) || GameFile::Exists(Said(at) + "/Resources"))
            return Said(goal) + " is inside another game (" + Said(at) + "). Choose a place outside it.";
    }
    return "";
}

std::string New(const std::string& starter, const std::string& folder, const std::string& title, unsigned random) {
    if (const std::string problem = Problem(folder, title); !problem.empty()) return problem;
    const fs::path from = fs::u8path(starter) / "Resources", goal = Clean(folder);
    if (!GameFile::Exists(Said(from))) return "The game that new ones are copied from is missing: " + Said(from) + ".";
    const auto failed = [&](const std::string& why) { return "The game couldn't be made in " + Said(goal) + ": " + why + "."; };

    // Made under another name first, so there is never half a game. A folder that is there stays, and
    // the game is made inside it.
    const bool there = Exists(goal);
    const fs::path work = (there ? goal : goal.parent_path()) / ("new-game-" + FourLetters(random));
    Unfinished unfinished;
    std::error_code ec;
    if (!there && !unfinished.MakeParents(goal.parent_path(), ec)) return failed(ec.message());
    if (!unfinished.Work(work, ec)) return failed(ec ? ec.message() : Said(work) + " is in the way");
    if (const std::string wrong = Copy(from, work / "Resources"); !wrong.empty()) return failed(wrong);
    if (const std::string wrong = Name(Said(work / "Resources"), title, NewSaves(title, random)); !wrong.empty()) return failed(wrong);
    if (there) Rename(work / "Resources", goal / "Resources", ec);
    else Rename(work, goal, ec);
    if (ec) return failed(ec.message());
    unfinished.Keep();
    return "";
}

std::string Documents() {
    fs::path documents;
#ifdef _WIN32
    wchar_t folder[MAX_PATH] = {};   // where the person moved it, OneDrive's included
    if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_PERSONAL, nullptr, 0, folder))) documents = folder;
#else
    const char* home = std::getenv("HOME");
    if (home && *home) {
        documents = fs::u8path(home) / "Documents";
        // ~/.config/user-dirs.dirs: XDG_DOCUMENTS_DIR="$HOME/Dokumente"
        const char* config = std::getenv("XDG_CONFIG_HOME");
        std::ifstream dirs((config && *config ? fs::u8path(config) : fs::u8path(home) / ".config") / "user-dirs.dirs");
        const std::string key = "XDG_DOCUMENTS_DIR=\"";
        for (std::string line; std::getline(dirs, line);) {
            if (line.rfind(key, 0) != 0) continue;
            std::string value = line.substr(key.size(), line.rfind('"') - key.size());
            if (value.rfind("$HOME", 0) == 0) value = home + value.substr(5);
            if (!value.empty() && value[0] == '/') documents = fs::u8path(value);
        }
    }
#endif
    std::error_code ec;
    if (documents.empty()) documents = fs::current_path(ec);
    return Said((documents / "RPGEngine Games").lexically_normal());
}

}  // namespace GameFolder
