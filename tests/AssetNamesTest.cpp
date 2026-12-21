// Every file the JSON data and code refer to must exist with exactly that name.
// Windows and macOS ignore case in file names, Linux doesn't, so a reference to
// "POKEBALL.png" works on Windows and breaks the Linux build. These tests list
// each folder and compare names exactly, so they fail on Windows too.
#include "ResourcePaths.hpp"

#include <iterator>
#include <regex>
#include "TestHelpers.hpp"
#include <filesystem>
#include <fstream>
#include <map>
#include <nlohmann/json.hpp>
#include <set>

namespace fs = std::filesystem;
using json = nlohmann::json;

namespace {

// True if `relative` (under Resources/) exists with exactly this spelling.
bool ExistsExactly(const std::string& relative) {
    static std::map<std::string, std::set<std::string>> listings;
    fs::path full = fs::u8path(ResourcePaths::Root() + "/" + relative);
    const std::string dir = full.parent_path().u8string();
    auto it = listings.find(dir);
    if (it == listings.end()) {
        std::set<std::string> names;
        std::error_code ec;
        for (const auto& entry : fs::directory_iterator(full.parent_path(), ec))
            names.insert(entry.path().filename().u8string());
        it = listings.emplace(dir, std::move(names)).first;
    }
    return it->second.count(full.filename().u8string()) > 0;
}

json Load(const std::string& relative) {
    std::ifstream f(fs::u8path(ResourcePaths::Root() + "/" + relative));
    EXPECT_TRUE(f.is_open()) << relative;
    return f.is_open() ? json::parse(f) : json::object();
}

// The array inside {"key": [...]} or a bare array.
const json& List(const json& j, const char* key) {
    return j.is_object() && j.contains(key) ? j[key] : j;
}

}  // namespace

class AssetNamesTest : public GameDataTest {};

TEST_F(AssetNamesTest, DataFilesExist) {
    for (const char* f : {"data/items.json", "data/npcs.json", "data/props.json",
                          "data/tiles.json", "data/bgm_mapping.json"})
        EXPECT_TRUE(ExistsExactly(f)) << f;
}

TEST_F(AssetNamesTest, TileTextures) {
    const json tiles = Load("data/tiles.json");
    for (const auto& t : List(tiles, "tiles")) {
        const std::string tex = t.value("texture", "");
        if (!tex.empty()) {
            EXPECT_TRUE(ExistsExactly("tiles/" + tex)) << tex;
        }
    }
}

TEST_F(AssetNamesTest, PropAndItemTextures) {
    const json props = Load("data/props.json");
    for (const auto& p : List(props, "props")) {
        if (!p.contains("textures") || !p["textures"].is_array()) continue;   // animated sequences
        for (const auto& tex : p["textures"])
            EXPECT_TRUE(ExistsExactly("props/" + tex.get<std::string>())) << tex;
    }
    const json items = Load("data/items.json");
    for (const auto& item : List(items, "items")) {
        // Map draws items lying on the ground from props/, shops and the bag from items/.
        const std::string tex = item.value("texture", ""), shop = item.value("shopTexture", "");
        if (!tex.empty()) {
            EXPECT_TRUE(ExistsExactly("props/" + tex)) << tex;
        }
        if (!shop.empty()) {
            EXPECT_TRUE(ExistsExactly("items/" + shop)) << shop;
        }
    }
}

TEST_F(AssetNamesTest, NpcSprites) {
    // NPC::LoadSprites needs <texture>_Down.png; other directions fall back to it.
    const json npcs = Load("data/npcs.json");
    for (const auto& n : List(npcs, "npcs")) {
        const std::string tex = n.value("texture", "");
        if (tex.empty() || tex == "NONE" || !n.value("visible", true)) continue;
        EXPECT_TRUE(ExistsExactly("npcs/" + tex + "_Down.png")) << "npc " << n.value("id", -1) << ": " << tex;
    }
}

TEST_F(AssetNamesTest, Music) {
    const json bgm = Load("data/bgm_mapping.json");
    for (const auto& [key, value] : bgm.items()) {
        if (!value.is_string()) continue;
        const std::string path = value.get<std::string>();
        EXPECT_TRUE(ExistsExactly(path.substr(1))) << key << ": " << path;
    }
}

// Asset paths written in code, such as ResourcePath("/UI/x.png") or
// TILE_DIR + "/Water1.png", name files that exist with exactly that spelling.
// (Bag and shop once loaded itemstorage_bg.PNG, which fails on Linux.)
TEST_F(AssetNamesTest, PathsInCodeExist) {
    const std::regex literal(
        R"re((ResourcePath\(|RES \+ |ResourcePaths::Root\(\) \+\s*|TILE_DIR \+ )"(/?[^"]+\.(png|PNG|mp3|wav|ttf|json|csv|txt))")re");
    int paths = 0;
    std::vector<fs::directory_entry> files;
    for (const char* folder : {"/engine/src", "/games/detective"})
        for (const auto& entry : fs::directory_iterator(fs::u8path(std::string(RPGENGINE_SOURCE_DIR) + folder))) files.push_back(entry);
    for (const auto& entry : files) {
        std::ifstream f(entry.path());
        const std::string code((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        for (std::sregex_iterator m(code.begin(), code.end(), literal), end; m != end; ++m) {
            std::string path = (*m)[2].str();
            if (!path.empty() && path[0] == '/') path.erase(0, 1);
            if ((*m)[1].str().rfind("TILE_DIR", 0) == 0) path = "tiles/" + path;
            ++paths;
            EXPECT_TRUE(ExistsExactly(path)) << entry.path().filename().u8string() << ": \"" << path
                                             << "\" not found with this spelling under Resources/";
        }
    }
    EXPECT_GT(paths, 10);
}
