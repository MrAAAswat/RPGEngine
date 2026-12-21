#include "ResourcePaths.hpp"
#include "Util/Logger.hpp"
#include <SDL_filesystem.h>
#include <SDL_stdinc.h>
#include <cstdlib>
#include <filesystem>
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

} // namespace ResourcePaths::Detail

namespace ResourcePaths {

const std::string& Root() {
    static const std::string root = Detail::FindRoot();
    return root;
}

std::string Get(const std::string& relative) {
    if (relative.empty()) return Root();
    if (relative[0] == '/' || relative[0] == '\\') return Root() + relative;
    return Root() + "/" + relative;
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
