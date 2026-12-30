#include "FileNames.hpp"

#include <algorithm>
#include <cctype>
#include <set>

namespace {
constexpr size_t LONGEST = 60;   // characters, not bytes

bool IsDevice(std::string name) {   // "con", "COM1.txt"
    name = name.substr(0, name.find('.'));
    while (!name.empty() && name.back() == ' ') name.pop_back();
    std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    static const std::set<std::string> plain = {"CON", "PRN", "AUX", "NUL", "CONIN$", "CONOUT$"};
    if (plain.count(name)) return true;
    return name.size() == 4 && (name.compare(0, 3, "COM") == 0 || name.compare(0, 3, "LPT") == 0) && name[3] >= '0' && name[3] <= '9';
}
}  // namespace

std::string FileNames::For(const std::string& title) {
    std::string name;
    size_t characters = 0;
    for (const char c : title) {
        const auto byte = static_cast<unsigned char>(c);
        const bool refused = byte < 0x20 || byte == 0x7F || std::string("<>:\"/\\|?*").find(c) != std::string::npos;
        const char kept = refused ? ' ' : c;
        if (kept == ' ' && (name.empty() || name.back() == ' ')) continue;   // one space, none in front
        if ((byte & 0xC0) != 0x80 && ++characters > LONGEST) break;          // never inside a character
        name += kept;
    }
    while (!name.empty() && (name.back() == ' ' || name.back() == '.')) name.pop_back();
    return IsDevice(name) ? "The " + name : name;
}
