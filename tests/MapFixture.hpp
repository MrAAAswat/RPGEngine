#pragma once
// A small Resources folder in the temp directory for the map preview, map
// commands and map viewer tests, and images that exist only in memory.
#include "ContentTools.hpp"
#include "MapCatalog.hpp"
#include "MapPreview.hpp"
#include "PngIO.hpp"

#include <gtest/gtest.h>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

// Images by path: sizes for the ones that "exist"; anything else fails to load.
class FakeImages : public ImageSource {
public:
    std::map<std::string, std::pair<int, int>> sizes;
    std::map<std::string, uint32_t> colors;        // the fill; gray if not given
    std::map<std::string, std::string> problems;   // loads, but the game can't draw it
    std::set<std::string> corrupt;                 // the file is there, but isn't an image
    const LoadedImage& Load(const std::string& path) override {
        LoadedImage& img = m_Cache[path];
        img = LoadedImage{};
        if (auto it = sizes.find(path); it != sizes.end()) {
            const auto c = colors.find(path);
            img.rgba = Rgba::Blank(it->second.first, it->second.second, c == colors.end() ? 0xFF808080 : c->second);
            img.ok = true;
            if (auto p = problems.find(path); p != problems.end()) img.problem = p->second;
        } else {
            img.problem = "can't load " + path;
            img.missing = corrupt.count(path) == 0;
        }
        return img;
    }

private:
    std::map<std::string, LoadedImage> m_Cache;
};

// A Resources folder with a 4x3 map "T":
//   ground: grass everywhere
//   props:  -1,    7, -1, 990
//           -1, 5620, -1,  -1      5620 is unknown
//          103,   -1,300, 999      NPC 103 (visibleIf), item 300, a wall
// and a 3x2 map "X" on the other side of its warps, with a door at (1,0).
class Fixture {
public:
    Fixture() : m_Dir(std::filesystem::temp_directory_path() /
                      (std::string("rpgengine_map_") + ::testing::UnitTest::GetInstance()->current_test_info()->name())) {
        std::filesystem::remove_all(m_Dir);
        std::filesystem::create_directories(m_Dir / "data");
        std::filesystem::create_directories(m_Dir / "maps");
        Data("tiles.json", R"({"tiles": [{"id": 0, "texture": "Grass1.png", "walkable": true}]})");
        Data("props.json", R"({"props": [
            {"id": 7, "comment": "BOX", "textures": ["Box.png"], "offsetY": 24.0, "zIndex": 0.4, "dynamicZ": false, "walkable": false},
            {"id": 8, "comment": "TOWER", "textures": ["Tower.png"], "zIndex": 0.4, "dynamicZ": false, "walkable": false},
            {"id": 990, "comment": "DOOR", "walkable": false},
            {"id": 999, "comment": "WALL", "walkable": false}]})");
        Data("npcs.json", R"({"npcs": [
            {"id": 103, "texture": "Chief", "visibleIf": [{"flag": "x"}]},
            {"id": 104, "texture": "Chief", "visible": false},
            {"id": 105, "texture": "Foo"}]})");
        Data("items.json", R"({"items": [{"id": 300, "name": "Card", "texture": "Card.png"}]})");
        Map("T", "0,0,0,0\n0,0,0,0\n0,0,0,0\n", " -1,   7, -1, 990\n -1,5620, -1,  -1\n103,  -1,300, 999\n");
        Map("X", "0,0,0\n0,0,0\n", "-1,990,-1\n-1,-1,-1\n");
        Connections(
               "// warps\n"
               "T 0 0 -> X 1 1\n"     // walkable, but no door next to it
               "T 2 0 -> X 1 1\n"     // fine: door at (3,0)
               "T 3 2 -> X 1 1\n"     // on the wall: not walkable, no door
               "X 0 0 -> T 2 1\n"     // lands on grass: fine
               "X 2 0 -> T 3 2\n");   // lands on the wall
        const std::string r = Root();
        images.sizes = {{r + "/tiles/Grass1.png", {16, 16}}, {r + "/props/Box.png", {16, 16}},
                        {r + "/props/Tower.png", {16, 200}}, {r + "/props/Card.png", {16, 16}},
                        {r + "/npcs/Chief_Down.png", {16, 24}}, {r + "/npcs/Grant_Down.png", {16, 24}}};
    }
    ~Fixture() {
        std::error_code ec;
        std::filesystem::remove_all(m_Dir, ec);
    }
    void Data(const std::string& file, const std::string& text) const {
        std::ofstream(m_Dir / "data" / file, std::ios::binary) << text;
    }
    void Map(const std::string& name, const std::string& ground, const std::string& props) const {
        std::ofstream(m_Dir / "maps" / (name + "_ground.csv"), std::ios::binary) << ground;
        std::ofstream(m_Dir / "maps" / (name + "_props.csv"), std::ios::binary) << props;
    }
    void Connections(const std::string& text) const {
        std::ofstream(m_Dir / "maps" / "connections.txt", std::ios::binary) << text;
    }
    std::string Root() const { return m_Dir.generic_u8string(); }
    std::string PropsCsv(const std::string& map) const { return Root() + "/maps/" + map + "_props.csv"; }

    // Writes every image in `images` as a real PNG, for tests that use PngIO.
    void WritePngs() const {
        for (const auto& [path, size] : images.sizes) {
            const auto c = images.colors.find(path);
            std::error_code ec;
            std::filesystem::create_directories(std::filesystem::u8path(path).parent_path(), ec);
            std::string error;
            EXPECT_TRUE(PngIO::SavePng(
                Rgba::Blank(size.first, size.second, c == images.colors.end() ? 0xFF808080 : c->second), path, error))
                << error;
        }
    }

    Scene Build(const std::string& map) {
        std::vector<std::string> errors;
        catalog = MapCatalog::Load(Root(), errors);
        EXPECT_TRUE(errors.empty());
        return MapPreview::Build(map, catalog, images, ContentTools::ReadWarps(Root(), nullptr));
    }

    FakeImages images;
    MapCatalog catalog;

private:
    std::filesystem::path m_Dir;
};
