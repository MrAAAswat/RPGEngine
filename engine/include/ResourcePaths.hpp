#pragma once
#include <string>
#include <vector>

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
    // Get("UI/Box.png") and Get("/UI/Box.png") are the same. A file that isn't
    // there but is in AssetsFrom() is taken from there.
    std::string Get(const std::string& relative);

    // The folder that Root()/assets-from.txt names on its first line (relative
    // to the root, or absolute), or "" if there is none. A game whose own folder
    // doesn't hold every file takes the missing ones from there: the sample and
    // Lost Property, run on their source folders (the map viewer's "Play from
    // here"), use the main game's pictures and fonts. Their build copies have
    // everything, so it changes nothing there.
    const std::string& AssetsFrom();
    // An absolute path under Root() as Get() would give it: the same path,
    // unless the file is missing there and AssetsFrom() has it. For paths the
    // code builds from Root() itself (sprites, animation frames).
    std::string Fallback(const std::string& path);
    std::vector<std::string> Fallback(std::vector<std::string> paths);

    // The font for `kind`: "text" (conversations, lists, the title page) or "menu" (the start menu and the
    // settings). Fonts/text.ttf and Fonts/menu.ttf, a game's own; a game with only text.ttf uses it for
    // both. Without them The Finals' fonts, "power clear.ttf" and "micross.ttf".
    std::string Font(const std::string& kind);
    // Whether that font is a game's own.
    bool HasOwnFont(const std::string& kind);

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
        // AssetsFrom() of `root`: normalised, '/', no trailing slash; "" if not a folder.
        std::string ReadAssetsFrom(const std::string& root);
        // Get()'s path for `relative` (no leading slash) with these folders.
        std::string Resolve(const std::string& root, const std::string& from, const std::string& relative);
        // Font()'s path with these folders.
        std::string FontIn(const std::string& root, const std::string& from, const std::string& kind);
        // For tests that need the whole game on a copy: Root() (and AssetsFrom())
        // are `root` until the next call. Returns the root before.
        std::string UseRoot(const std::string& root);
    }

} // namespace ResourcePaths

// Short form used throughout the game code.
inline std::string ResourcePath(const std::string& relative) {
    return ResourcePaths::Get(relative);
}
