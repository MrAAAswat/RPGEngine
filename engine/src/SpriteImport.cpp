#include "SpriteImport.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <map>

namespace fs = std::filesystem;

namespace SpriteImport {
namespace {

std::string Lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

bool IsAlnum(char c) { return std::isalnum(static_cast<unsigned char>(c)) != 0; }

// A file name's words: split at anything but letters and digits, where a small letter meets
// a capital, and where letters meet digits ("JanitorDown2" → janitor, down, 2). Lower case.
std::vector<std::string> Words(const std::string& file) {
    const std::string stem = fs::u8path(file).stem().u8string();
    std::vector<std::string> words;
    std::string word;
    auto flush = [&] {
        if (!word.empty()) words.push_back(Lower(word));
        word.clear();
    };
    for (size_t i = 0; i < stem.size(); ++i) {
        const char c = stem[i];
        if (!IsAlnum(c)) {
            flush();
            continue;
        }
        if (!word.empty()) {
            const char p = word.back();
            const bool caseTurn = std::islower(static_cast<unsigned char>(p)) && std::isupper(static_cast<unsigned char>(c));
            const bool kindTurn = (std::isdigit(static_cast<unsigned char>(p)) != 0) != (std::isdigit(static_cast<unsigned char>(c)) != 0);
            if (caseTurn || kindTurn) flush();
        }
        word += c;
    }
    flush();
    return words;
}

std::optional<Dir> DirOf(const std::string& word) {
    if (word == "down" || word == "front" || word == "south") return Dir::DOWN;
    if (word == "up" || word == "back" || word == "north") return Dir::UP;
    if (word == "left" || word == "west") return Dir::LEFT;
    if (word == "right" || word == "east") return Dir::RIGHT;
    return std::nullopt;
}

// Where the direction word is (the last one), or words.size().
size_t DirIndex(const std::vector<std::string>& words) {
    for (size_t i = words.size(); i-- > 0;)
        if (DirOf(words[i])) return i;
    return words.size();
}

std::string Lowered(Dir d) { return Lower(DirName(d)); }

std::string FileName(const std::string& path) { return fs::u8path(path).filename().u8string(); }

std::string What(Dir d, int frame) {
    return frame <= 1 ? "the " + Lowered(d) + " picture" : "step " + std::to_string(frame) + " of " + Lowered(d);
}

std::string Size(glm::ivec2 s) { return std::to_string(s.x) + "x" + std::to_string(s.y); }

}  // namespace

const char* DirName(Dir d) {
    switch (d) {
        case Dir::DOWN: return "Down";
        case Dir::UP: return "Up";
        case Dir::LEFT: return "Left";
        case Dir::RIGHT: return "Right";
    }
    return "Down";
}

std::optional<Pick> Guess(const std::string& file) {
    const std::vector<std::string> words = Words(file);
    const size_t at = DirIndex(words);
    if (at == words.size()) return std::nullopt;
    Pick pick{file, *DirOf(words[at]), 1};
    for (size_t i = at + 1; i < words.size(); ++i)
        if (std::isdigit(static_cast<unsigned char>(words[i][0]))) {
            const int n = std::atoi(words[i].c_str());
            if (n > 3) return std::nullopt;   // the game has a standing picture and two steps
            pick.frame = std::max(n, 1);
            break;
        }
    return pick;
}

std::string NameFrom(const std::vector<std::string>& files) {
    std::vector<std::string> shared;
    bool first = true;
    for (const auto& file : files) {
        std::vector<std::string> words = Words(file);
        words.resize(std::min(DirIndex(words), words.size()));
        if (first) shared = words;
        else {
            size_t n = 0;
            while (n < shared.size() && n < words.size() && shared[n] == words[n]) ++n;
            shared.resize(n);
        }
        first = false;
    }
    std::string name;
    for (const auto& w : shared) {
        if (w.empty()) continue;
        name += static_cast<char>(std::toupper(static_cast<unsigned char>(w[0])));
        name += w.substr(1);
    }
    if (!name.empty() && std::isdigit(static_cast<unsigned char>(name[0]))) return "";
    return name;
}

std::string Target(const std::string& name, Dir dir, int frame) {
    return "npcs/" + name + "_" + DirName(dir) + (frame > 1 ? std::to_string(frame) : "") + ".png";
}

Plan Make(const std::string& name, const std::vector<Pick>& picks, const std::vector<std::string>& existing,
          const std::function<Picture(const std::string&)>& look) {
    Plan plan;
    auto problem = [&](const std::string& text) { plan.problems.push_back(text); };

    const bool nameOk = !name.empty() && std::isalpha(static_cast<unsigned char>(name[0])) &&
                        std::all_of(name.begin(), name.end(), [](char c) { return IsAlnum(c) || c == '_'; });
    if (name.empty())
        problem("give the pictures a name: a person's look is chosen by it (letters, digits and _, starting with a letter)");
    else if (!nameOk)
        problem("\"" + name + "\" can't be a picture's name: use letters, digits and _, starting with a letter");
    if (picks.empty()) problem("choose the pictures: drop PNG files on the window, or type the folder they are in");

    std::map<std::pair<Dir, int>, std::string> slots;
    for (const auto& pick : picks) {
        const std::string file = FileName(pick.file);
        if (Lower(fs::u8path(pick.file).extension().u8string()) != ".png") problem(file + " isn't a PNG picture");
        if (pick.frame < 1 || pick.frame > 3) {
            problem(file + ": a person has a standing picture and steps 2 and 3, no more");
            continue;
        }
        const auto key = std::make_pair(pick.dir, pick.frame);
        if (slots.count(key)) problem(slots[key] + " and " + file + " are both " + What(pick.dir, pick.frame));
        else slots[key] = file;
    }
    for (const auto& [key, file] : slots)
        if (key.second > 1 && !slots.count({key.first, 1}))
            problem(file + " is " + What(key.first, key.second) + ", but there is no " + Lowered(key.first) +
                    " picture for it to go with: add one, or make this one the " + Lowered(key.first) + " picture");

    // Any file this look could use (NPC::BuildWalkCycle) that is there already, in any letters.
    if (nameOk) {
        std::map<std::string, std::string> theirs;   // lower case → as it is written
        for (const auto& e : existing) theirs.emplace(Lower(e), e);
        bool clash = false;
        for (Dir d : {Dir::DOWN, Dir::UP, Dir::LEFT, Dir::RIGHT})
            for (int frame = 1; frame <= 3 && !clash; ++frame) {
                const std::string file = Target(name, d, frame).substr(5);   // without "npcs/"
                const auto it = theirs.find(Lower(file));
                if (it == theirs.end()) continue;
                clash = true;
                if (it->second == file)
                    problem("there are pictures called " + name + " already (npcs/" + file + "): choose another name");
                else
                    problem("npcs/" + it->second + " is there already, in other letters than " + file +
                            ": Windows would write over it, and on Linux a person would get one or the other "
                            "by chance; choose another name");
            }
    }

    // Sizes: unreadable files are problems; odd ones notes.
    std::vector<std::pair<std::string, glm::ivec2>> sizes;
    for (const auto& pick : picks) {
        const Picture p = look ? look(pick.file) : PngLook(pick.file);
        if (!p.problem.empty()) problem(FileName(pick.file) + ": " + p.problem);
        else if (p.size.x <= 0 || p.size.y <= 0) problem(FileName(pick.file) + " can't be read as a PNG picture");
        else sizes.emplace_back(FileName(pick.file), p.size);
    }
    if (!sizes.empty()) {
        const auto odd = std::find_if(sizes.begin(), sizes.end(), [&](const auto& s) { return s.second != sizes[0].second; });
        if (odd != sizes.end())
            plan.notes.push_back("the pictures aren't all the same size (" + sizes[0].first + " is " + Size(sizes[0].second) +
                                 ", " + odd->first + " " + Size(odd->second) + "): the person will jump as they turn or step");
        else if (sizes[0].second != glm::ivec2(USUAL_W, USUAL_H))
            plan.notes.push_back("the pictures are " + Size(sizes[0].second) + "; most people here are " +
                                 std::to_string(USUAL_W) + "x" + std::to_string(USUAL_H) +
                                 " (drawn three times as big), so this person will look a different size");
    }

    // What the game does about missing directions (NPC::LoadSprites) and steps (BuildWalkCycle).
    // The down picture is how a look is found (the editor's list, MapCatalog::NpcSprite, the checks).
    auto has = [&](Dir d) { return slots.count({d, 1}) > 0; };
    if (!picks.empty() && !has(Dir::DOWN))
        problem("there is no down picture (the person facing you): a look is found by it; say which picture it is");
    if (has(Dir::DOWN)) {
        if (!has(Dir::UP)) plan.notes.push_back("no up picture: facing up, they look as they do facing down");
        if (!has(Dir::LEFT))
            plan.notes.push_back(std::string("no left picture: facing left, they look as they do facing ") +
                                 (has(Dir::RIGHT) ? "right" : "down"));
        if (!has(Dir::RIGHT))
            plan.notes.push_back(std::string("no right picture: facing right, they look as they do facing ") +
                                 (has(Dir::LEFT) ? "left" : "down"));
        std::string still;
        for (Dir d : {Dir::DOWN, Dir::UP, Dir::LEFT, Dir::RIGHT})
            if (has(d) && !slots.count({d, 2}) && !slots.count({d, 3})) still += (still.empty() ? "" : ", ") + Lowered(d);
        if (!still.empty())
            plan.notes.push_back("no steps for " + still + ": walking that way they glide without stepping (add steps 2 and 3)");
    }

    if (!plan.problems.empty()) return plan;
    std::vector<Pick> sorted = picks;
    std::sort(sorted.begin(), sorted.end(), [](const Pick& a, const Pick& b) {
        return std::make_pair(static_cast<int>(a.dir), a.frame) < std::make_pair(static_cast<int>(b.dir), b.frame);
    });
    for (const auto& pick : sorted) plan.copies.emplace_back(pick.file, Target(name, pick.dir, pick.frame));
    return plan;
}

glm::ivec2 PngSize(const std::string& file) {
    std::ifstream in(fs::u8path(file), std::ios::binary);
    unsigned char head[24] = {};
    if (!in.read(reinterpret_cast<char*>(head), sizeof head)) return {0, 0};
    static const unsigned char SIGNATURE[8] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n'};
    if (!std::equal(SIGNATURE, SIGNATURE + 8, head) || std::string(reinterpret_cast<char*>(head + 12), 4) != "IHDR")
        return {0, 0};
    auto big = [&](int at) {
        return static_cast<int>((head[at] << 24) | (head[at + 1] << 16) | (head[at + 2] << 8) | head[at + 3]);
    };
    return {big(16), big(20)};
}

Picture PngLook(const std::string& file) { return {PngSize(file), ""}; }

}  // namespace SpriteImport
