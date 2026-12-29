#include "GameExport.hpp"

#include "Fields.hpp"
#include "FileNames.hpp"
#include "GameConfig.hpp"
#include "MapCatalog.hpp"
#include "MapChecks.hpp"
#include "ResourcePaths.hpp"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <map>
#include <random>
#include <set>
#include <thread>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace fs = std::filesystem;
using nlohmann::json;

namespace GameExport {

namespace {

// ---- Links. The standard library on Windows (MinGW) follows them without saying so.

bool IsLink(const fs::path& path) {
#ifdef _WIN32
    WIN32_FIND_DATAW found;
    const HANDLE handle = FindFirstFileW(path.wstring().c_str(), &found);
    if (handle == INVALID_HANDLE_VALUE) return false;
    FindClose(handle);
    // Only these two: files that OneDrive keeps are "reparse points" as well.
    return (found.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0 &&
           (found.dwReserved0 == IO_REPARSE_TAG_SYMLINK || found.dwReserved0 == IO_REPARSE_TAG_MOUNT_POINT);
#else
    std::error_code ec;
    return fs::is_symlink(fs::symlink_status(path, ec));
#endif
}

// Where a file or folder really is, every link on the way followed.
fs::path RealPath(const fs::path& path) {
#ifdef _WIN32
    const HANDLE handle = CreateFileW(path.wstring().c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                                      OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr);
    if (handle != INVALID_HANDLE_VALUE) {
        std::wstring real(32768, L'\0');
        const DWORD n = GetFinalPathNameByHandleW(handle, real.data(), static_cast<DWORD>(real.size()), 0);
        CloseHandle(handle);
        if (n > 0 && n < real.size()) return fs::path(real.substr(0, n));
    }
#else
    std::error_code real;
    if (fs::path found = fs::canonical(path, real); !real) return found;
#endif
    std::error_code ec;
    return fs::absolute(path, ec).lexically_normal();
}

// Both as RealPath gives them.
bool Inside(const fs::path& path, const fs::path& folder) {
    auto rest = std::mismatch(folder.begin(), folder.end(), path.begin(), path.end()).first;
    while (rest != folder.end() && rest->empty()) ++rest;   // after the slash of a drive's top
    return rest == folder.end();
}

bool Exists(const fs::path& path) {   // also a link that leads nowhere
    std::error_code ec;
    return IsLink(path) || fs::exists(fs::symlink_status(path, ec));
}

// ---- The files of a folder.

bool IsHidden(const std::string& name) { return !name.empty() && name[0] == '.'; }

// The files under `root`/`folder` ("" = root) as paths from `root`, without dot files. A linked
// folder isn't gone into: it goes to `links`. Returns why a folder can't be read, or "".
std::string ListFiles(const std::string& root, const std::string& folder, std::vector<std::string>& files, std::vector<std::string>& links) {
    std::error_code ec;
    const fs::path at = folder.empty() ? fs::u8path(root) : fs::u8path(root) / fs::u8path(folder);
    fs::directory_iterator it(at, ec);
    for (; !ec && it != fs::directory_iterator(); it.increment(ec)) {
        const std::string name = it->path().filename().u8string();
        if (IsHidden(name)) continue;
        const std::string relative = folder.empty() ? name : folder + "/" + name;
        std::error_code kind;
        if (fs::is_directory(it->path(), kind)) {
            if (IsLink(it->path())) links.push_back(relative);
            else if (const std::string error = ListFiles(root, relative, files, links); !error.empty()) return error;
        } else {
            files.push_back(relative);
        }
    }
    return ec ? "can't read the folder " + at.u8string() + ": " + ec.message() : "";
}

// Whether a folder has a file by exactly that name: Windows alone would take "box.png" for "Box.png".
class ExactNames {
public:
    explicit ExactNames(std::string root) : m_Root(std::move(root)) {}
    bool Has(const std::string& relative) {
        std::string folder;
        const fs::path path = fs::u8path(relative);
        for (const auto& part : path) {
            const std::string name = part.u8string();
            if (Names(folder).count(name) == 0) return false;
            folder += (folder.empty() ? "" : "/") + name;
        }
        return !folder.empty();
    }

private:
    const std::set<std::string>& Names(const std::string& folder) {
        const auto known = m_Folders.find(folder);
        if (known != m_Folders.end()) return known->second;
        std::set<std::string>& names = m_Folders[folder];
        std::error_code ec;
        for (fs::directory_iterator it(fs::u8path(m_Root + "/" + folder), ec); !ec && it != fs::directory_iterator(); it.increment(ec))
            names.insert(it->path().filename().u8string());
        return names;
    }

    std::string m_Root;
    std::map<std::string, std::set<std::string>> m_Folders;
};

// ---- What a game loads.

json ReadJson(const std::string& path) {
    std::ifstream in(fs::u8path(path));
    json file = json::parse(in, nullptr, false);
    return file.is_discarded() ? json() : file;
}

// Every file the game may ask for by a name in its data or in the code, as paths from its Resources.
// Whole folders aside: UI/, player/ and Fonts/ are taken as they are.
std::set<std::string> FilesByName(const std::string& resources, const std::string& from) {
    std::set<std::string> files;
    std::vector<std::string> ignored;   // --check names what is wrong in the data
    const MapCatalog catalog = MapCatalog::Load(resources, ignored);
    const auto relative = [&](const std::string& path) { return path.substr(std::min(path.size(), catalog.root.size() + 1)); };
    // NPC::LoadSprites: four facings of up to three pictures; Grant for somebody without any.
    const auto standsIn = [&](const std::string& root, const std::string& base, const char* facing) {
        std::error_code ec;
        return fs::is_regular_file(fs::u8path(root + "/" + base + facing + ".png"), ec);
    };
    const auto addPerson = [&](const std::string& base) {
        bool any = false;
        for (const char* facing : {"_Down", "_Up", "_Left", "_Right"}) {
            for (const char* step : {"", "2", "3"}) files.insert(base + facing + step + ".png");
            any = any || standsIn(resources, base, facing) || standsIn(from, base, facing);
        }
        return any;
    };
    for (const CatalogEntry& e : catalog.Entries()) {
        for (const auto& image : e.images) {
            const std::string path = relative(image);
            if (e.kind != EntryKind::NPC) files.insert(path);
            else if (!addPerson(path)) addPerson(path.substr(0, path.find_last_of('/') + 1) + "Grant");
        }
        if (e.kind == EntryKind::TILE && e.id == GameConfig::TILE_WATER_SOLID)   // Map::Water
            for (int i = 1; i <= 7; ++i) files.insert("tiles/Water" + std::to_string(i) + ".png");
    }
    // ItemDatabase: the picture in the bag and in shops.
    const json items = ReadJson(ResourcePaths::Detail::Resolve(resources, from, "data/items.json"));   // it may be borrowed too
    if (items.is_object() && items.contains("items") && items["items"].is_array())
        for (const auto& item : items["items"])
            if (item.is_object())
                if (const std::string picture = Fields(item).Text("shopTexture", ""); !picture.empty()) files.insert("items/" + picture);
    // App::GetMapBGM: without a "DEFAULT", a map without a line of its own plays the code's.
    auto music = MapChecks::ReadMusic(ReadJson(resources + "/data/bgm_mapping.json"), ignored);
    if (music.count("DEFAULT") == 0) music["DEFAULT"] = "/audio/bgm/Route 1.mp3";
    for (const auto& [map, path] : music)
        if (const size_t start = path.find_first_not_of("/\\"); start != std::string::npos) files.insert(path.substr(start));
    // Data files the game reads through ResourcePath, so also from the other folder.
    for (const char* data : {"data/items.json", "data/display.json", "data/dialogues.json", "data/triggers.json", "data/zones.json",
                             "maps/connections.txt"})
        files.insert(data);
    return files;
}

struct Used {
    std::string from;                  // the other folder; "" if there is none
    std::vector<std::string> files;    // sorted
    std::vector<std::string> notes;
    std::string error;                 // a folder that can't be read
};

// A linked folder that is left out.
std::string LinkNote(const std::string& folder) {
    return folder + " wasn't copied: it is a link to another folder, so the game will lack the files in it";
}

Used FindUsed(const std::string& resources) {
    Used used;
    used.from = ResourcePaths::Detail::ReadAssetsFrom(resources);
    ExactNames own(resources), other(used.from);
    std::set<std::string> wanted;
    for (const std::string& name : FilesByName(resources, used.from)) {
        const fs::path path = fs::u8path(name).lexically_normal();
        if (path.empty() || path.has_root_path() || *path.begin() == "..") {
            used.notes.push_back(name + " wasn't copied: it is outside the game's Resources folder");
            continue;
        }
        wanted.insert(path.generic_u8string());
    }
    if (used.from.empty()) return used;
    std::error_code ec;
    for (const std::string& name : wanted) {
        if (own.Has(name)) continue;
        if (!other.Has(name)) {   // Windows would find it all the same, so the author never sees it missing
            if (!fs::exists(fs::u8path(resources + "/" + name), ec) && fs::exists(fs::u8path(used.from + "/" + name), ec))
                used.notes.push_back(name + " wasn't copied: in " + used.from + " its name has other letters (capitals)");
            continue;
        }
        if (fs::is_regular_file(fs::u8path(used.from + "/" + name), ec)) used.files.push_back(name);
    }
    for (const char* folder : {"UI", "player", "Fonts"}) {
        if (!other.Has(folder)) continue;
        if (IsLink(fs::u8path(used.from) / folder)) {
            used.notes.push_back(LinkNote(folder));
            continue;
        }
        std::vector<std::string> files, links;
        if (const std::string error = ListFiles(used.from, folder, files, links); !error.empty()) used.error = error;
        for (const auto& link : links) used.notes.push_back(LinkNote(link));
        for (const auto& file : files)
            if (!own.Has(file)) used.files.push_back(file);
    }
    std::sort(used.files.begin(), used.files.end());
    used.files.erase(std::unique(used.files.begin(), used.files.end()), used.files.end());
    return used;
}

// ---- Making the folder.

struct Failed {   // thrown inside Export only
    std::string why;
};

void MakeFolder(const fs::path& folder) {
    std::error_code ec;
    fs::create_directories(folder, ec);
    if (ec) throw Failed{"can't make the folder " + folder.u8string() + ": " + ec.message()};
}

void CopyFile(const fs::path& source, const fs::path& to) {
    MakeFolder(to.parent_path());
    std::error_code ec;
    if (fs::exists(to, ec)) return;   // the game's own file comes first (on Windows also one in other letters)
    fs::copy_file(source, to, ec);
    if (ec) throw Failed{"can't copy " + source.u8string() + ": " + ec.message()};
    std::error_code sizes;
    if (fs::file_size(source, sizes) != fs::file_size(to, sizes) || sizes) throw Failed{"can't copy all of " + source.u8string()};
    // A read-only file stays removable, for whoever gets the game (and for a failed export).
    fs::permissions(to, fs::perms::owner_read | fs::perms::owner_write, fs::perm_options::add, ec);
}

// `files` of `base`, except what a link takes from outside it.
void CopyFiles(const std::string& base, const std::vector<std::string>& files, const fs::path& to, std::vector<std::string>& notes) {
    const fs::path real = RealPath(fs::u8path(base));
    for (const auto& file : files) {
        const fs::path source = fs::u8path(base) / fs::u8path(file);
        std::error_code ec;
        if (!Inside(RealPath(source), real)) notes.push_back(file + " wasn't copied: it is a link to a place outside " + base + ", so the game will lack it");
        else if (fs::is_regular_file(source, ec)) CopyFile(source, to / fs::u8path(file));
        else notes.push_back(file + " wasn't copied: it isn't an ordinary file");
    }
}

// All of one of the Studio's own folders; `what` for the message when it isn't whole.
void CopyFolder(const std::string& folder, const std::string& what, const fs::path& to, std::vector<std::string>& notes) {
    std::vector<std::string> files, links;
    const std::string error = ListFiles(folder, "", files, links);
    if (!error.empty() || files.empty()) throw Failed{"the Studio isn't whole: " + what + " should be in " + folder};
    CopyFiles(folder, files, to, notes);
}

#ifndef _WIN32
// "Ubuntu 24.04.1 LTS", or "" if the system doesn't say.
std::string SystemName() {
    std::ifstream in("/etc/os-release");
    const std::string key = "PRETTY_NAME=";
    for (std::string line; std::getline(in, line);)
        if (line.rfind(key, 0) == 0) {
            std::string name = line.substr(key.size());
            name.erase(std::remove(name.begin(), name.end(), '"'), name.end());
            return name;
        }
    return "";
}
#endif

std::string ReadMe(const GameFile& game, const std::string& program) {
    std::string title = game.title;
    std::replace_if(title.begin(), title.end(), [](char c) { return static_cast<unsigned char>(c) < 0x20; }, ' ');
    std::string text = title + "\n\n";
#ifdef _WIN32
    text += "To play, open \"" + program + "\". If this came as a zip file, unpack all of it first.\n"
            "Keep everything in this folder together: the game needs it.\n\n"
            "Windows may say that it protected your PC, because the publisher is unknown.\n"
            "If you trust who gave you this game, click \"More info\", then \"Run anyway\".\n\n"
            "It runs on 64-bit Windows 10 (version 1903, from 2019) or newer. Nothing has to be installed.\n\n"
            "Your saves are in %APPDATA%\\" + game.saves + "\n"
            "(type that in the address bar of a folder's window).\n\n";
#else
    const std::string system = SystemName();
    text += "To play, open \"" + program + "\". If this came as an archive, unpack all of it first.\n"
            "Keep everything in this folder together: the game needs it.\n\n"
            "If it doesn't open, allow it to run: in the file's properties, or in a terminal in this folder:\n"
            "    chmod +x \"./" + program + "\"\n"
            "    \"./" + program + "\"\n\n"
            "It was made on " + (system.empty() ? "Linux" : system) + ". It runs on the same release of that system or a newer one,\n"
            "and on others about as new, on the same kind of processor.\n\n"
            "Your saves are in ~/.local/share/" + game.saves + "\n\n";
#endif
    text += "The licences of the software in this game are in the folder \"licences\".\n"
            "The game draws its text with the work of the FreeType Team (www.freetype.org).\n";
#ifdef _WIN32
    std::string lines;
    for (const char c : text) lines += c == '\n' ? std::string("\r\n") : std::string(1, c);
    return lines;
#else
    return text;
#endif
}

// The folders on the way to `path` that aren't there yet, the deepest first. A broken link is there.
std::vector<fs::path> Missing(fs::path path) {
    std::vector<fs::path> missing;
    while (!Exists(path) && path.has_parent_path() && path.parent_path() != path) {
        missing.push_back(path);
        path = path.parent_path();
    }
    return missing;
}

fs::path GoalOf(const std::string& into) {
    std::error_code ec;
    const fs::path goal = fs::absolute(fs::u8path(into), ec).lexically_normal();
    return goal.has_filename() ? goal : goal.parent_path();   // "games/"
}

std::string RandomName() {
    std::random_device random;
    std::string name = ".rpgengine-export-";
    for (int i = 0; i < 8; ++i) name += "0123456789abcdef"[random() % 16];
    return name;
}

// Gives the finished folder its name: the first of "T", "T 2", "T 3" ... that nothing has.
fs::path Rename(const fs::path& built, const fs::path& into, const std::string& name) {
    int refused = 0;
    for (int n = 1; n < 10000; ++n) {
        const fs::path goal = into / fs::u8path(n == 1 ? name : name + " " + std::to_string(n));
        while (!Exists(goal)) {
            std::error_code ec;
            fs::rename(built, goal, ec);
            if (!ec) return goal;
            // A virus scanner may still be reading the new program.
            if (++refused > 20) throw Failed{"can't name the folder " + goal.u8string() + ": " + ec.message()};
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
    }
    throw Failed{"there are too many folders named " + name + " in " + into.u8string()};
}

}  // namespace

std::vector<std::string> UsedFrom(const std::string& resources) { return FindUsed(resources).files; }

std::string WhyNotInto(const std::string& resourcesFolder, const std::string& into) {
    std::error_code ec;
    const fs::path goal = GoalOf(into);
    if (!fs::exists(goal.root_path(), ec)) return "there is no " + goal.root_path().u8string();   // a stick taken out
    // The part that is there: what isn't yet can't be the game's.
    const std::vector<fs::path> missing = Missing(goal);
    const fs::path there = missing.empty() ? goal : missing.back().parent_path();
    if (!fs::is_directory(there, ec))
        return there.u8string() + (IsLink(there) ? " is a link to a place that isn't there" : " isn't a folder that can be opened");
    const fs::path resources = fs::absolute(fs::u8path(resourcesFolder), ec).lexically_normal();
    const fs::path own = resources.parent_path();
    const bool wholeDrive = own == own.root_path();   // Resources at the top of a stick: only that is the game's
    const fs::path real = RealPath(there);
    if ((!wholeDrive && Inside(real, RealPath(own))) || Inside(real, RealPath(resources)))
        return "choose a place outside the game's own folder (" + own.u8string() + ")";
    return "";
}

Result Export(const From& from, const GameFile& game, const std::string& into) {
    Result result;
    result.error = WhyNotInto(from.resources, into);
    if (!result.error.empty()) return result;
    std::error_code ec;
    const fs::path goal = GoalOf(into);
    const fs::path resources = fs::u8path(from.resources);
    std::vector<fs::path> made;   // by this export, so a failure takes these away and no others
    fs::path building;
    try {
        std::string name = FileNames::For(game.title);
        if (name.empty()) name = "Game";
        if (!fs::is_regular_file(fs::u8path(from.program), ec)) throw Failed{"the Studio isn't whole: the player should be " + from.program};
        std::string program = name + fs::u8path(from.program).extension().u8string();
        for (const char* taken : {"Resources", "ptsd-assets", "licences", "READ ME.txt"})   // a game called "Resources", on Linux
            if (program == taken) program += " Game";
        if (fs::exists(resources / "assets-from.txt", ec) && ResourcePaths::Detail::ReadAssetsFrom(from.resources).empty())
            throw Failed{"the folder that assets-from.txt names isn't there, so the pictures it lends the game can't be copied"};

        const std::vector<fs::path> missing = Missing(goal);
        for (auto folder = missing.rbegin(); folder != missing.rend(); ++folder) {
            if (fs::create_directory(*folder, ec)) made.push_back(*folder);
            if (ec) throw Failed{"can't make the folder " + folder->u8string() + ": " + ec.message()};
        }
        const fs::path temporary = goal / fs::u8path(RandomName());
        if (!fs::create_directory(temporary, ec)) throw Failed{"can't write in " + goal.u8string() + (ec ? ": " + ec.message() : "")};
        building = temporary;

        std::vector<std::string> files, links;
        if (const std::string error = ListFiles(from.resources, "", files, links); !error.empty()) throw Failed{error};
        // What the editor keeps, and the folder the pictures below come from, stay here.
        files.erase(std::remove_if(files.begin(), files.end(),
                                   [](const std::string& f) { return f == "assets-from.txt" || f.rfind("mapview/", 0) == 0; }),
                    files.end());
        for (const auto& link : links) result.notes.push_back(LinkNote(link));
        CopyFiles(from.resources, files, building / "Resources", result.notes);
        const Used used = FindUsed(from.resources);
        if (!used.error.empty()) throw Failed{used.error};
        result.notes.insert(result.notes.end(), used.notes.begin(), used.notes.end());
        if (!used.files.empty()) CopyFiles(used.from, used.files, building / "Resources", result.notes);

        CopyFolder(from.shaders, "its shaders", building / "ptsd-assets" / "shaders", result.notes);
        CopyFolder(from.licences, "the licences", building / "licences", result.notes);
        CopyFile(fs::u8path(from.program), building / fs::u8path(program));
        fs::permissions(building / fs::u8path(program), fs::perms::owner_exec | fs::perms::group_exec | fs::perms::others_exec,
                        fs::perm_options::add, ec);
        std::ofstream readMe(building / "READ ME.txt", std::ios::binary);
        readMe << ReadMe(game, program);
        readMe.close();
        if (!readMe) throw Failed{"can't write READ ME.txt"};

        result.folder = Rename(building, goal, name).generic_u8string();
#ifndef NDEBUG
        result.notes.push_back("this Studio is a Debug build, so the game is large and slow: export with a Release one to give it away");
#endif
        return result;
    } catch (const Failed& failed) {
        result.error = failed.why;
    } catch (const std::exception& e) {   // a name the system can't turn into text
        result.error = e.what();
    }
    result.notes.clear();
    if (!building.empty() && (fs::remove_all(building, ec), ec)) result.error += "; what was begun is left in " + building.u8string();
    for (auto folder = made.rbegin(); folder != made.rend(); ++folder) fs::remove(*folder, ec);   // only while empty
    return result;
}

}  // namespace GameExport
