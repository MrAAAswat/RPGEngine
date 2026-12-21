#pragma once
#include <string>

// Where the game's read-only data (Resources/) and per-user files (saves,
// settings) live. Both are found at runtime, so a build can be copied to
// another folder or machine.
//
// Resources/ is the first of:
//   1. $RPGENGINE_RESOURCE_DIR, if set
//   2. a Resources/ folder next to the executable (`cmake --install` puts it there)
//   3. the source tree's Resources/ (DEV_RESOURCE_DIR, for running from the build folder)
//   4. Resources/ in the working directory
//
// User files go in $RPGENGINE_USER_DIR if set, otherwise SDL's per-user folder:
//   Windows  %APPDATA%\RPGEngine
//   Linux    ~/.local/share/RPGEngine
//   macOS    ~/Library/Application Support/RPGEngine
namespace ResourcePaths {

    // Absolute path of the Resources/ folder, without a trailing slash.
    const std::string& Root();

    // Root() + "/" + relative. A leading slash in `relative` is allowed:
    // Get("UI/Box.png") and Get("/UI/Box.png") are the same.
    std::string Get(const std::string& relative);

    // Folder for saves and settings (created if missing), without a trailing slash.
    const std::string& UserDir();
    // Which folder that is under SDL's per-user folder: the game's. Call before UserDir.
    void SetUserFolder(const std::string& name);

    // UserDir() + "/" + fileName.
    std::string UserFile(const std::string& fileName);

    // Copies save_slot_*.json and settings.json from the working directory
    // into UserDir() if they aren't there yet (saves from before user folders).
    // Returns how many files were copied.
    int MigrateLegacyUserFiles();

    // Uncached building blocks of the functions above, for tests.
    namespace Detail {
        std::string FindRoot();
        std::string FindUserDir();
        int CopyLegacyUserFiles(const std::string& fromDir, const std::string& toDir);
    }

} // namespace ResourcePaths

// Short form used throughout the game code.
inline std::string ResourcePath(const std::string& relative) {
    return ResourcePaths::Get(relative);
}
