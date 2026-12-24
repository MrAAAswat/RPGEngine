#include "PlayScript.hpp"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <map>
#include <sstream>

using json = nlohmann::json;

namespace {

std::string Upper(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return s;
}

std::string Trim(const std::string& s) {
    const auto begin = s.find_first_not_of(" \t\r");
    if (begin == std::string::npos) return "";
    const auto end = s.find_last_not_of(" \t\r");
    return s.substr(begin, end - begin + 1);
}

std::vector<std::string> Words(const std::string& s) {
    std::istringstream in(s);
    std::vector<std::string> words;
    for (std::string w; in >> w;) words.push_back(w);
    return words;
}

// A whole non-negative number, or nullopt.
std::optional<int> Number(const std::string& s) {
    if (s.empty() || s.size() > 7 || !std::all_of(s.begin(), s.end(), ::isdigit)) return std::nullopt;
    return std::stoi(s);
}

json ParseValue(const std::string& text) {
    try {
        return json::parse(text);
    } catch (const json::exception&) {
        return text;   // a bare word is a string
    }
}

// The rest of `line` after the first `n` words.
std::string AfterWords(const std::string& line, int n) {
    size_t pos = 0;
    for (int i = 0; i < n; ++i) {
        pos = line.find_first_not_of(" \t", pos);
        pos = line.find_first_of(" \t", pos);
        if (pos == std::string::npos) return "";
    }
    return Trim(line.substr(pos));
}

}  // namespace

std::optional<Util::Keycode> KeyFromName(const std::string& name) {
    using K = Util::Keycode;
    static const std::map<std::string, K> keys = {
        {"UP", K::UP},       {"DOWN", K::DOWN},       {"LEFT", K::LEFT},     {"RIGHT", K::RIGHT},
        {"ESCAPE", K::ESCAPE}, {"ESC", K::ESCAPE},    {"RETURN", K::RETURN}, {"ENTER", K::RETURN},
        {"SPACE", K::SPACE}, {"TAB", K::TAB},         {"LSHIFT", K::LSHIFT}, {"RSHIFT", K::RSHIFT},
        {"SHIFT", K::LSHIFT}, {"BACKSPACE", K::BACKSPACE},
    };
    const std::string upper = Upper(name);
    if (upper.size() == 1 && upper[0] >= 'A' && upper[0] <= 'Z')
        return static_cast<K>(static_cast<int>(K::A) + (upper[0] - 'A'));
    if (upper.size() == 1 && upper[0] >= '1' && upper[0] <= '9')
        return static_cast<K>(static_cast<int>(K::NUM_1) + (upper[0] - '1'));
    if (upper == "0") return K::NUM_0;
    const auto it = keys.find(upper);
    if (it == keys.end()) return std::nullopt;
    return it->second;
}

PlayScript ParsePlayScript(const std::string& text, const std::string& file) {
    using Kind = PlayCommand::Kind;
    PlayScript script;
    script.file = file;

    std::istringstream in(text);
    std::string raw;
    for (int lineNo = 1; std::getline(in, raw); ++lineNo) {
        // '#' starts a comment, except inside a quoted value.
        bool quoted = false;
        size_t cut = raw.size();
        for (size_t i = 0; i < raw.size(); ++i) {
            if (raw[i] == '"') quoted = !quoted;
            if (raw[i] == '#' && !quoted) { cut = i; break; }
        }
        const std::string line = Trim(raw.substr(0, cut));
        if (line.empty()) continue;

        const auto words = Words(line);
        const std::string verb = Upper(words[0]);
        PlayCommand cmd;
        cmd.line = lineNo;
        cmd.text = line;
        std::string error;

        auto keysFrom = [&](size_t first, size_t last) {   // words[first, last)
            for (size_t i = first; i < last; ++i) {
                const auto key = KeyFromName(words[i]);
                if (!key) { error = "unknown key \"" + words[i] + "\""; return; }
                cmd.keys.push_back(*key);
            }
            if (cmd.keys.empty()) error = "no keys";
        };

        if (verb == "WAIT") {
            cmd.kind = Kind::WAIT;
            const auto n = words.size() == 2 ? Number(words[1]) : std::nullopt;
            if (!n) error = "expected: wait FRAMES";
            else cmd.count = *n;
        } else if (verb == "PRESS") {
            cmd.kind = Kind::PRESS;
            keysFrom(1, words.size());
        } else if (verb == "HOLD") {
            cmd.kind = Kind::HOLD;
            const auto n = words.size() >= 3 ? Number(words.back()) : std::nullopt;
            if (!n) error = "expected: hold KEY [KEY...] FRAMES";
            else { cmd.count = *n; keysFrom(1, words.size() - 1); }
        } else if (verb == "WALK") {
            cmd.kind = Kind::WALK;
            const auto n = words.size() == 3 ? Number(words[2]) : std::nullopt;
            const std::string dir = words.size() > 1 ? Upper(words[1]) : "";
            if (!n || *n == 0 || (dir != "UP" && dir != "DOWN" && dir != "LEFT" && dir != "RIGHT"))
                error = "expected: walk Up|Down|Left|Right TILES";
            else { cmd.count = *n; cmd.keys.push_back(*KeyFromName(dir)); }
        } else if (verb == "EXPECT" || verb == "WAIT_UNTIL") {
            cmd.kind = verb == "EXPECT" ? Kind::EXPECT : Kind::WAIT_UNTIL;
            std::string valueText = AfterWords(line, 2);
            cmd.count = 600;
            // wait_until PATH VALUE max N: at most N frames.
            const size_t n = words.size();
            if (cmd.kind == Kind::WAIT_UNTIL && n >= 5 && Upper(words[n - 2]) == "MAX") {
                if (const auto frames = Number(words[n - 1])) {
                    cmd.count = *frames;
                    valueText = Trim(valueText.substr(0, valueText.rfind(words[n - 2])));
                } else {
                    error = "expected: wait_until PATH VALUE [max FRAMES]";
                }
            }
            if (n < 3) error = "expected: " + words[0] + " PATH VALUE";
            else { cmd.path = words[1]; cmd.value = ParseValue(valueText); }
        } else if (verb == "DUMP") {
            cmd.kind = Kind::DUMP;
            if (words.size() != 2) error = "expected: dump NAME";
            else cmd.name = words[1];
        } else if (verb == "CHECK_MAP") {
            cmd.kind = Kind::CHECK_MAP;
            if (words.size() != 2) error = "expected: check_map MAP|all";
            else cmd.name = words[1];
        } else if (verb == "FLAG") {
            cmd.kind = Kind::DO;
            if (words.size() != 2) error = "expected: flag NAME";
            else cmd.value = {{"set_flag", words[1]}};
        } else if (verb == "GIVE") {
            cmd.kind = Kind::DO;
            const auto n = words.size() == 3 ? Number(words[2]) : std::optional<int>(1);
            if ((words.size() != 2 && words.size() != 3) || !n || *n == 0) error = "expected: give ITEM [COUNT]";
            else cmd.value = {{"give_item", {{"item", words[1]}, {"count", *n}}}};
        } else if (verb == "WARP") {
            cmd.kind = Kind::DO;
            if (words.size() != 4 || !Number(words[2]) || !Number(words[3])) error = "expected: warp MAP X Y";
            else cmd.value = {{"warp", AfterWords(line, 1)}};
        } else if (verb == "DO") {
            cmd.kind = Kind::DO;
            try {
                cmd.value = json::parse(AfterWords(line, 1));
                if (!cmd.value.is_object() && !cmd.value.is_array()) error = "expected: do {effect} or do [effects]";
            } catch (const json::exception&) {
                error = "expected: do {effect} or do [effects] (JSON)";
            }
        } else if (verb == "TALK") {
            cmd.kind = Kind::TALK;
            const auto id = words.size() == 2 ? Number(words[1]) : std::nullopt;
            if (!id) error = "expected: talk NPC_ID";
            else cmd.value = *id;
        } else if (verb == "INTERACT") {
            cmd.kind = Kind::INTERACT;
            const auto x = words.size() == 3 ? Number(words[1]) : std::nullopt;
            const auto y = words.size() == 3 ? Number(words[2]) : std::nullopt;
            if (!x || !y) error = "expected: interact X Y";
            else cmd.value = {*x, *y};
        } else if (verb == "ANSWER") {
            cmd.kind = Kind::ANSWER;
            cmd.count = 600;
            cmd.name = AfterWords(line, 1);
            if (!cmd.name.empty() && cmd.name.front() == '"') {
                try {
                    const json text = json::parse(cmd.name);
                    if (text.is_string()) cmd.name = text.get<std::string>();
                    else error = "expected: answer TEXT";
                } catch (const json::exception&) {
                    error = "expected: answer TEXT (a quoted one is JSON: \"Yes.\")";
                }
            }
            if (error.empty() && cmd.name.empty()) error = "expected: answer TEXT";
        } else if (verb == "SETTLE") {
            cmd.kind = Kind::SETTLE;
            cmd.count = 600;
            if (words.size() == 3 && Upper(words[1]) == "MAX" && Number(words[2])) cmd.count = *Number(words[2]);
            else if (words.size() != 1) error = "expected: settle [max FRAMES]";
        } else if (verb == "QUIT") {
            cmd.kind = Kind::QUIT;
        } else if (verb == "PLAY") {
            cmd.kind = Kind::PLAY;
            if (words.size() != 1) error = "expected: play (nothing after it)";
        } else {
            error = "unknown command \"" + words[0] + "\"";
        }

        if (error.empty() && !script.commands.empty() && script.commands.back().kind == Kind::PLAY)
            error = "nothing can come after play (line " + std::to_string(script.commands.back().line) +
                    "): the player has the game then";
        if (!error.empty())
            script.errors.push_back(file + ":" + std::to_string(lineNo) + ": " + error);
        else
            script.commands.push_back(std::move(cmd));
    }
    return script;
}

PlayScript LoadPlayScript(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f.is_open()) {
        PlayScript script;
        script.file = path;
        script.errors.push_back(path + ": cannot open the script");
        return script;
    }
    std::ostringstream text;
    text << f.rdbuf();
    return ParsePlayScript(text.str(), path);
}

json LookupStatePath(const json& state, const std::string& path) {
    const json* node = &state;
    size_t start = 0;
    while (start <= path.size()) {
        const size_t dot = path.find('.', start);
        const std::string part = path.substr(start, dot == std::string::npos ? std::string::npos : dot - start);
        if (!node->is_object() || !node->contains(part)) return nullptr;
        node = &(*node)[part];
        if (dot == std::string::npos) break;
        start = dot + 1;
    }
    return *node;
}
