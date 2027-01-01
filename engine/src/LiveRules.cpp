#include "LiveRules.hpp"

#include "ItemDatabase.hpp"

#include <filesystem>
#include <fstream>
#include <vector>

namespace fs = std::filesystem;

namespace {

// Data files no rule is read from.
const std::set<std::string> NOT_READ{"npcs.json", "triggers.json", "zones.json", "props.json", "tiles.json", "bgm_mapping.json", "display.json"};

// The data files under `root`, by name.
std::vector<fs::path> DataFiles(const std::string& root, const std::set<std::string>& but) {
    std::map<std::string, fs::path> files;
    std::error_code ec;
    for (const auto& e : fs::directory_iterator(fs::u8path(root) / "data", ec)) {
        const std::string name = e.path().filename().u8string();
        if (e.is_regular_file(ec) && e.path().extension() == ".json" && but.count(name) == 0) files[name] = e.path();
    }
    std::vector<fs::path> out;
    for (const auto& [name, path] : files) out.push_back(path);
    return out;
}

}  // namespace

LiveRules::LiveRules(std::string root) : m_Root(std::move(root)) { Make(); }

LiveRules::Stamps LiveRules::Now() const {
    Stamps stamps;
    for (const auto& path : DataFiles(m_Root, NOT_READ)) {
        std::error_code ec;
        const auto size = fs::file_size(path, ec);
        stamps[path.filename().u8string()] = {size, static_cast<long long>(fs::last_write_time(path, ec).time_since_epoch().count())};
    }
    return stamps;
}

void LiveRules::Make() {
    m_Stamps = Now();
    ItemDatabase::Load(m_Root + "/data/items.json");   // item names, for the forms' pickers and checks
    m_Before = std::move(m_Rules);
    m_Rules = std::make_unique<ContentTools::GameRuleSet>();
}

bool LiveRules::Poll() {
    const Stamps now = Now();
    if (now == m_Stamps) return false;
    if (!Broken(m_Root, NOT_READ).empty()) {
        m_Stamps = now;   // looked at again when one is saved again
        return false;
    }
    Make();
    return true;
}

std::string LiveRules::Broken(const std::string& root, const std::set<std::string>& but) {
    for (const auto& path : DataFiles(root, but)) {
        std::ifstream in(path, std::ios::binary);
        try {
            if (in) const auto whole = nlohmann::json::parse(in);
        } catch (const nlohmann::json::exception& e) {
            const std::string what = e.what();
            const size_t at = what.find("at line "), end = at == std::string::npos ? at : what.find(',', at);
            return path.filename().u8string() + " isn't valid JSON" + (end == std::string::npos ? "" : " (" + what.substr(at + 3, end - at - 3) + ")");
        }
    }
    return "";
}
