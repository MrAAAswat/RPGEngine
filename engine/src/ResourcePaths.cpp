#include "ResourcePaths.hpp"
#include "Util/Logger.hpp"
#include <SDL_filesystem.h>
#include <SDL_stdinc.h>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <system_error>
#include <vector>

namespace fs = std::filesystem;

namespace {

std::string s_UserFolder = "RPGEngine";

std::string EnvVar(const char* name) {
    const char* value = std::getenv(name);
    return value ? std::string(value) : std::string();
}

// Normalised absolute path with forward slashes and no trailing slash.
std::string Clean(const fs::path& p) {
    std::error_code ec;
    fs::path abs = fs::absolute(p, ec);
    std::string s = (ec ? p : abs).lexically_normal().generic_string();
    while (s.size() > 1 && s.back() == '/') s.pop_back();
    return s;
}

bool IsDir(const fs::path& p) {
    std::error_code ec;
    return fs::is_directory(p, ec);
}

std::string ExecutableDir() {
    char* base = SDL_GetBasePath();   // works before SDL_Init
    if (!base) return {};
    std::string dir(base);
    SDL_free(base);
    return dir;
}

} // namespace

namespace ResourcePaths::Detail {

std::string FindRoot() {
    std::vector<std::pair<std::string, fs::path>> candidates;

    if (std::string env = EnvVar("RPGENGINE_RESOURCE_DIR"); !env.empty())
        candidates.push_back({"RPGENGINE_RESOURCE_DIR", fs::u8path(env)});
    if (std::string exe = ExecutableDir(); !exe.empty())
        candidates.push_back({"next to the executable", fs::u8path(exe) / "Resources"});
#ifdef DEV_RESOURCE_DIR
    candidates.push_back({"source tree", fs::u8path(DEV_RESOURCE_DIR)});
#endif
    candidates.push_back({"working directory", fs::path("Resources")});

    for (const auto& [label, path] : candidates) {
        if (IsDir(path)) {
            std::string root = Clean(path);
            LOG_INFO("Resources: {} ({})", root, label);
            return root;
        }
    }
    LOG_ERROR("Resources folder not found (checked $RPGENGINE_RESOURCE_DIR, next to the "
              "executable, the source tree and the working directory). Using ./Resources.");
    return Clean(fs::path("Resources"));
}

std::string FindUserDir() {
    fs::path dir;
    if (std::string env = EnvVar("RPGENGINE_USER_DIR"); !env.empty()) {
        dir = fs::u8path(env);
    } else if (char* pref = SDL_GetPrefPath("", s_UserFolder.c_str())) {
        dir = fs::u8path(pref);
        SDL_free(pref);
    } else {
        LOG_ERROR("No per-user folder ({}); saving in the working directory.", SDL_GetError());
        dir = fs::current_path();
    }

    std::error_code ec;
    fs::create_directories(dir, ec);
    if (ec) LOG_ERROR("Couldn't create {}: {}", dir.u8string(), ec.message());
    std::string clean = Clean(dir);
    LOG_INFO("User files: {}", clean);
    return clean;
}

int CopyLegacyUserFiles(const std::string& fromDir, const std::string& toDir) {
    std::error_code ec;
    const fs::path from = fs::u8path(fromDir);
    const fs::path to = fs::u8path(toDir);
    if (fs::equivalent(from, to, ec)) return 0;

    std::vector<std::string> names = {"settings.json"};
    for (int i = 0; i < 3; ++i) names.push_back("save_slot_" + std::to_string(i) + ".json");

    int copied = 0;
    for (const auto& name : names) {
        const fs::path src = from / name;
        const fs::path dst = to / name;
        if (!fs::exists(src, ec) || fs::exists(dst, ec)) continue;
        if (fs::copy_file(src, dst, ec)) {
            ++copied;
            LOG_INFO("Copied {} to {} (the old file is left where it was)", name, toDir);
        } else {
            LOG_ERROR("Couldn't copy {} to {}: {}", name, toDir, ec.message());
        }
    }
    return copied;
}

std::string ReadAssetsFrom(const std::string& root) {
    std::ifstream in(fs::u8path(root) / "assets-from.txt");
    std::string line;
    if (!in || !std::getline(in, line)) return "";
    while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
    if (line.empty()) return "";
    fs::path from = fs::u8path(line);
    if (from.is_relative()) from = fs::u8path(root) / from;
    std::error_code ec;
    if (!fs::is_directory(from, ec)) return "";
    std::string out = from.lexically_normal().generic_u8string();
    while (out.size() > 1 && out.back() == '/') out.pop_back();
    return out;
}

std::string Resolve(const std::string& root, const std::string& from, const std::string& relative) {
    const std::string own = relative.empty() ? root : root + "/" + relative;
    if (from.empty() || relative.empty()) return own;
    std::error_code ec;
    if (fs::exists(fs::u8path(own), ec)) return own;
    const std::string other = from + "/" + relative;
    return fs::exists(fs::u8path(other), ec) ? other : own;
}

std::string FontIn(const std::string& root, const std::string& from, const std::string& kind) {
    std::error_code ec;
    const std::vector<std::string> own = kind == "text" ? std::vector<std::string>{"text"} : std::vector<std::string>{kind, "text"};
    for (const auto& name : own)
        if (const std::string path = Resolve(root, from, "Fonts/" + name + ".ttf"); fs::exists(fs::u8path(path), ec)) return path;
    return Resolve(root, from, kind == "text" ? "Fonts/power clear.ttf" : "Fonts/micross.ttf");
}

} // namespace ResourcePaths::Detail

namespace ResourcePaths {

namespace {
std::string& RootSlot() {
    static std::string root = Detail::FindRoot();
    return root;
}
std::string& FromSlot() {
    static std::string from = Detail::ReadAssetsFrom(RootSlot());
    return from;
}
}  // namespace

const std::string& Root() { return RootSlot(); }

const std::string& AssetsFrom() { return FromSlot(); }

std::string Detail::UseRoot(const std::string& root) {
    std::string before = RootSlot();
    RootSlot() = root;
    FromSlot() = ReadAssetsFrom(root);
    return before;
}

std::string Fallback(const std::string& path) {
    if (AssetsFrom().empty()) return path;
    const std::string prefix = Root() + "/";
    if (path.compare(0, prefix.size(), prefix) != 0) return path;
    size_t rest = prefix.size();
    while (rest < path.size() && (path[rest] == '/' || path[rest] == '\\')) ++rest;
    return Detail::Resolve(Root(), AssetsFrom(), path.substr(rest));
}

std::vector<std::string> Fallback(std::vector<std::string> paths) {
    for (auto& path : paths) path = Fallback(path);
    return paths;
}

std::string Get(const std::string& relative) {
    const size_t start = !relative.empty() && (relative[0] == '/' || relative[0] == '\\') ? 1 : 0;
    return Detail::Resolve(Root(), AssetsFrom(), relative.substr(start));
}

std::string Font(const std::string& kind) { return Detail::FontIn(Root(), AssetsFrom(), kind); }

bool HasOwnFont(const std::string& kind) {
    const std::string name = fs::u8path(Font(kind)).filename().u8string();
    return name == "text.ttf" || name == "menu.ttf";
}

void SetUserFolder(const std::string& name) { s_UserFolder = name; }

const std::string& UserDir() {
    static const std::string dir = Detail::FindUserDir();
    return dir;
}

std::string UserFile(const std::string& fileName) {
    return UserDir() + "/" + fileName;
}

int MigrateLegacyUserFiles() {
    std::error_code ec;
    const fs::path cwd = fs::current_path(ec);
    if (ec) return 0;
    return Detail::CopyLegacyUserFiles(cwd.u8string(), UserDir());
}

} // namespace ResourcePaths
