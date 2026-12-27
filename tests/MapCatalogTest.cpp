// MapCatalog: the map-facing fields of tiles/props/npcs/items.json, read
// without a window, on the real Resources/ and on small fixture folders.
#include "MapCatalog.hpp"
#include "MapFixture.hpp"
#include "TestHelpers.hpp"
#include "GameConfig.hpp"
#include "ResourcePaths.hpp"

#include <gtest/gtest.h>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <set>

namespace fs = std::filesystem;

namespace {

// A Resources folder in the temp directory with the four data files.
class FixtureRoot {
public:
    explicit FixtureRoot(const std::string& name) : m_Dir(fs::temp_directory_path() / ("rpgengine_catalog_" + name)) {
        fs::remove_all(m_Dir);
        fs::create_directories(m_Dir / "data");
        Write("tiles.json", R"({"tiles": [{"id": 0, "texture": "Grass1.png", "walkable": true}]})");
        Write("props.json", R"({"props": []})");
        Write("npcs.json", R"({"npcs": []})");
        Write("items.json", R"({"items": []})");
    }
    ~FixtureRoot() {
        std::error_code ec;
        fs::remove_all(m_Dir, ec);
    }
    void Write(const std::string& file, const std::string& text) const {
        std::ofstream(m_Dir / "data" / file, std::ios::binary) << text;
    }
    std::string Root() const { return m_Dir.generic_u8string(); }

private:
    fs::path m_Dir;
};

MapCatalog Load(const FixtureRoot& root, std::vector<std::string>& errors) {
    return MapCatalog::Load(root.Root(), errors);
}

std::string Join(const std::vector<std::string>& v) {
    std::string out;
    for (const auto& s : v) out += s + "\n";
    return out;
}

}  // namespace

TEST(MapCatalogTest, RealResourcesLoadWithoutErrors) {
    std::vector<std::string> errors;
    const MapCatalog catalog = MapCatalog::Load(ResourcePaths::Root(), errors);
    EXPECT_TRUE(errors.empty()) << Join(errors);
    EXPECT_GT(catalog.Entries().size(), 100u);
    ASSERT_NE(catalog.Find(562, false), nullptr);
    EXPECT_EQ(catalog.Find(562, false)->kind, EntryKind::PROP);
    ASSERT_NE(catalog.Find(0, true), nullptr);
    EXPECT_EQ(catalog.Find(0, true)->kind, EntryKind::TILE);
    EXPECT_EQ(catalog.Find(0, false), nullptr);   // 0 is a tile id, not a prop
}

TEST(MapCatalogTest, InvisiblePropsHaveNoImages) {
    std::vector<std::string> errors;
    const MapCatalog catalog = MapCatalog::Load(ResourcePaths::Root(), errors);
    for (int id : {GameConfig::PROP_INVISIBLE_WALL, GameConfig::PROP_INVISIBLE_DOOR, 24}) {
        const CatalogEntry* e = catalog.Find(id, false);
        ASSERT_NE(e, nullptr) << id;
        EXPECT_TRUE(e->images.empty()) << id;
        EXPECT_FALSE(e->walkable) << id;
    }
}

TEST(MapCatalogTest, WaterTileUsesWater1) {
    std::vector<std::string> errors;
    const MapCatalog catalog = MapCatalog::Load(ResourcePaths::Root(), errors);
    const CatalogEntry* water = catalog.Find(GameConfig::TILE_WATER_SOLID, true);
    ASSERT_NE(water, nullptr);
    ASSERT_EQ(water->images.size(), 1u);
    EXPECT_EQ(water->images[0], catalog.root + "/tiles/Water1.png");
}

TEST(MapCatalogTest, ItemsAreScale3FromProps) {
    FixtureRoot root("items");
    root.Write("items.json", R"({"items": [{"id": 300, "name": "Student Card", "texture": "StudentCard.png", "zIndex": 0.5}]})");
    std::vector<std::string> errors;
    const MapCatalog catalog = Load(root, errors);
    EXPECT_TRUE(errors.empty()) << Join(errors);
    const CatalogEntry* item = catalog.Find(300, false);
    ASSERT_NE(item, nullptr);
    EXPECT_EQ(item->kind, EntryKind::ITEM);
    EXPECT_EQ(item->label, "Student Card");
    EXPECT_FLOAT_EQ(item->drawScale, 3.0f);
    EXPECT_FLOAT_EQ(item->baseZ, 0.5f);   // items.json's zIndex (phase 36)
    EXPECT_FALSE(item->dynamicZ);
    EXPECT_FALSE(item->walkable);         // Map::IsWalkable step 3
    ASSERT_EQ(item->images.size(), 1u);
    EXPECT_EQ(item->images[0], root.Root() + "/props/StudentCard.png");
}

TEST(MapCatalogTest, ItemZFromItemsJson) {
    // Items are drawn at their zIndex in items.json (they were drawn at 0.1 whatever it said,
    // which tied with the ground's 0.1 tiles); without one, at 0.1 as before.
    FixtureRoot root("itemz");
    root.Write("items.json", R"({"items": [{"id": 300, "name": "Card", "texture": "StudentCard.png", "zIndex": 0.5},
                                           {"id": 301, "name": "Key", "texture": "Key.png"},
                                           {"id": 302, "name": "Coin", "texture": "Coin.png", "zIndex": 0.25}]})");
    std::vector<std::string> errors;
    const MapCatalog catalog = Load(root, errors);
    EXPECT_TRUE(errors.empty()) << Join(errors);
    ASSERT_NE(catalog.Find(300, false), nullptr);
    EXPECT_FLOAT_EQ(catalog.Find(300, false)->baseZ, 0.5f);
    EXPECT_FLOAT_EQ(catalog.Find(301, false)->baseZ, 0.1f);
    EXPECT_FLOAT_EQ(catalog.Find(302, false)->baseZ, 0.25f);
}

TEST(MapCatalogTest, PropOffsetIsWorldUnits) {
    FixtureRoot root("propoffset");
    root.Write("props.json", R"({"props": [{"id": 7, "comment": "DOORMAT", "textures": ["Mat.png"],
        "offsetX": -12.0, "offsetY": 24.0, "zIndex": 0.4, "dynamicZ": false, "walkable": true}]})");
    std::vector<std::string> errors;
    const MapCatalog catalog = Load(root, errors);
    EXPECT_TRUE(errors.empty()) << Join(errors);
    const CatalogEntry* prop = catalog.Find(7, false);
    ASSERT_NE(prop, nullptr);
    EXPECT_FLOAT_EQ(prop->offsetX, -16.0f);   // offset * SCALE / 3 (Map.cpp)
    EXPECT_FLOAT_EQ(prop->offsetY, 32.0f);
    EXPECT_FLOAT_EQ(prop->drawScale, GameConfig::SCALE);
    EXPECT_FLOAT_EQ(prop->baseZ, 0.4f);
    EXPECT_FALSE(prop->dynamicZ);
    EXPECT_TRUE(prop->walkable);
    EXPECT_EQ(prop->label, "DOORMAT");
    ASSERT_EQ(prop->images.size(), 1u);
    EXPECT_EQ(prop->images[0], root.Root() + "/props/Mat.png");
}

TEST(MapCatalogTest, PropDefaultsMatchTheGame) {
    FixtureRoot root("propdefaults");
    root.Write("props.json", R"({"props": [{"id": 8, "textures": "Box.png"}]})");
    std::vector<std::string> errors;
    const MapCatalog catalog = Load(root, errors);
    const CatalogEntry* prop = catalog.Find(8, false);
    ASSERT_NE(prop, nullptr);
    EXPECT_TRUE(prop->dynamicZ);   // Map.cpp:148
    EXPECT_TRUE(prop->walkable);
    EXPECT_FLOAT_EQ(prop->baseZ, 0.0f);
    EXPECT_EQ(prop->label, "Box.png");   // no comment: the texture names it
}

TEST(MapCatalogTest, NpcOffsetIsWorldUnits) {
    FixtureRoot root("npc");
    root.Write("npcs.json", R"({"npcs": [{"id": 103, "texture": "Chief", "visualOffsetY": 24.0, "facing": "Left",
        "sightRange": 3, "sightDirection": "Right", "visibleIf": [{"flag": "x"}],
        "dialogue": [{"lines": ["Sit down.", "Second line."]}]}]})");
    std::vector<std::string> errors;
    const MapCatalog catalog = Load(root, errors);
    EXPECT_TRUE(errors.empty()) << Join(errors);
    const CatalogEntry* npc = catalog.Find(103, false);
    ASSERT_NE(npc, nullptr);
    EXPECT_EQ(npc->kind, EntryKind::NPC);
    EXPECT_FLOAT_EQ(npc->offsetX, 0.0f);
    // 24 * 4/3, plus the 24 every Character is lifted by.
    EXPECT_FLOAT_EQ(npc->offsetY, 32.0f + TestCharacter().m_Transform.translation.y);
    EXPECT_FLOAT_EQ(npc->offsetY, 56.0f);
    EXPECT_FLOAT_EQ(npc->baseZ, 0.5f);   // Map.cpp:264-265 defaults
    EXPECT_TRUE(npc->dynamicZ);
    EXPECT_FALSE(npc->walkable);
    EXPECT_TRUE(npc->npcVisible);
    EXPECT_EQ(npc->facing, "Left");
    EXPECT_EQ(npc->sightRange, 3);
    EXPECT_EQ(npc->sightDirection, "Right");
    EXPECT_TRUE(npc->visibleIf.is_array());
    EXPECT_EQ(npc->label, "Sit down.");
    ASSERT_EQ(npc->images.size(), 1u);
    EXPECT_EQ(npc->images[0], root.Root() + "/npcs/Chief");   // the base; NpcSprite picks the file
}

TEST(MapCatalogTest, BadFieldTypeNamesFileAndField) {
    FixtureRoot root("badfield");
    root.Write("props.json", R"({"props": [{"id": 7, "textures": ["Mat.png"], "offsetX": "x"}]})");
    root.Write("tiles.json", R"({"tiles": [{"id": 3, "texture": "T.png", "walkable": "yes"}]})");
    std::vector<std::string> errors;
    const MapCatalog catalog = Load(root, errors);
    const std::set<std::string> got(errors.begin(), errors.end());
    EXPECT_TRUE(got.count("props.json: prop 7: offsetX: must be a number")) << Join(errors);
    EXPECT_TRUE(got.count("tiles.json: tile 3: walkable: must be true or false")) << Join(errors);
    ASSERT_NE(catalog.Find(7, false), nullptr);   // the entry stays, with the field's default
    EXPECT_FLOAT_EQ(catalog.Find(7, false)->offsetX, 0.0f);
}

TEST(MapCatalogTest, MissingAndBrokenFilesAreErrors) {
    FixtureRoot root("broken");
    root.Write("props.json", "{ not json");
    fs::remove(fs::u8path(root.Root()) / "data" / "items.json");
    std::vector<std::string> errors;
    Load(root, errors);
    bool parse = false, missing = false;
    for (const auto& e : errors) {
        parse |= e.rfind("props.json: ", 0) == 0;
        missing |= e.rfind("items.json: can't open ", 0) == 0;
    }
    EXPECT_TRUE(parse) << Join(errors);
    EXPECT_TRUE(missing) << Join(errors);
}

TEST(MapCatalogTest, SequenceTexturesExpand) {
    FixtureRoot root("sequence");
    root.Write("props.json", R"({"props": [{"id": 9, "textures": {"type": "sequence", "prefix": "Fire", "count": 3}}]})");
    std::vector<std::string> errors;
    const MapCatalog catalog = Load(root, errors);
    const CatalogEntry* prop = catalog.Find(9, false);
    ASSERT_NE(prop, nullptr);
    ASSERT_EQ(prop->images.size(), 3u);
    EXPECT_EQ(prop->images[0], root.Root() + "/props/Fire1.png");
    EXPECT_EQ(prop->images[2], root.Root() + "/props/Fire3.png");
}

TEST(MapCatalogTest, IdLocationDoesNotMatchInsideLongerId) {
    FixtureRoot root("idlocation");
    root.Write("props.json", "{\n  \"props\": [\n    {\"id\": 562, \"textures\": \"A.png\"},\n"
                             "    {\"id\": 56, \"textures\": \"B.png\"}\n  ]\n}\n");
    std::vector<std::string> errors;
    const MapCatalog catalog = Load(root, errors);
    ASSERT_NE(catalog.Find(56, false), nullptr);
    ASSERT_NE(catalog.Find(562, false), nullptr);
    EXPECT_EQ(catalog.Find(562, false)->line, 3);
    EXPECT_EQ(catalog.Find(56, false)->line, 4);
    EXPECT_EQ(catalog.Find(56, false)->col, 6);   // where "id" starts
    EXPECT_EQ(catalog.Find(56, false)->file, root.Root() + "/data/props.json");
}

TEST(MapCatalogTest, NpcSpriteCascade) {
    // Mirrors NPC::LoadSprites (NPC.cpp:305-335): missing directions borrow
    // from the others, and with no sprite at all the game draws Grant.
    auto only = [](std::set<std::string> files) {
        return [files](const std::string& path) { return files.count(path) > 0; };
    };
    const std::string b = "/r/npcs/Chief";
    const std::string g = "/r/npcs/Grant";
    auto all = only({b + "_Down.png", b + "_Up.png", b + "_Left.png", b + "_Right.png"});
    EXPECT_EQ(MapCatalog::NpcSprite(b, "Left", all), b + "_Left.png");
    EXPECT_EQ(MapCatalog::NpcSprite(b, "Down", only({b + "_Up.png"})), b + "_Up.png");
    EXPECT_EQ(MapCatalog::NpcSprite(b, "Right", only({b + "_Left.png", b + "_Down.png"})), b + "_Left.png");
    EXPECT_EQ(MapCatalog::NpcSprite(b, "Left", only({b + "_Right.png", b + "_Down.png"})), b + "_Right.png");
    EXPECT_EQ(MapCatalog::NpcSprite(b, "Up", only({b + "_Down.png"})), b + "_Down.png");
    EXPECT_EQ(MapCatalog::NpcSprite(b, "Down", only({b + "_Left.png"})), b + "_Left.png");
    EXPECT_EQ(MapCatalog::NpcSprite(b, "Down", only({b + "_Right.png"})), b + "_Right.png");
    EXPECT_EQ(MapCatalog::NpcSprite(b, "Left", only({g + "_Down.png"})), g + "_Down.png");
    EXPECT_EQ(MapCatalog::NpcSprite(b, "Down", only({})), "");
}

TEST(MapCatalogTest, StaticSolidTruthTable) {
    std::vector<std::string> errors;
    const MapCatalog catalog = MapCatalog::Load(ResourcePaths::Root(), errors);
    const int grass = GameConfig::TILE_GRASS, water = GameConfig::TILE_WATER_SOLID;
    EXPECT_FALSE(catalog.StaticSolid(grass, -1));
    EXPECT_FALSE(catalog.StaticSolid(grass, 0));
    EXPECT_TRUE(catalog.StaticSolid(water, -1));
    EXPECT_TRUE(catalog.StaticSolid(-1, -1));        // outside the map
    EXPECT_TRUE(catalog.StaticSolid(12345, -1));     // a tile id the game doesn't know
    EXPECT_TRUE(catalog.StaticSolid(grass, GameConfig::PROP_INVISIBLE_WALL));
    EXPECT_FALSE(catalog.StaticSolid(grass, 76));    // stairs: a walkable prop
    EXPECT_FALSE(catalog.StaticSolid(grass, 103));   // NPCs aren't static (IsWalkable step 4)

    int anItem = -1;
    for (const auto& e : catalog.Entries())
        if (e.kind == EntryKind::ITEM) anItem = e.id;
    ASSERT_NE(anItem, -1);
    EXPECT_TRUE(catalog.StaticSolid(grass, anItem));   // an item lying there blocks
}

TEST(MapCatalogTest, EveryRealEntryHasALabel) {
    std::vector<std::string> errors;
    const MapCatalog catalog = MapCatalog::Load(ResourcePaths::Root(), errors);
    for (const auto& e : catalog.Entries()) EXPECT_FALSE(e.label.empty()) << e.file << " id " << e.id;
}

TEST(MapCatalogTest, TheMovingCarIsACharacterWithAFixedZ) {
    // Prop 204 is spawned as a Vehicle (Map.cpp:422): lifted like every
    // Character, and Vehicle.cpp:14 turns dynamic z off.
    FixtureRoot root("car");
    root.Write("props.json", R"({"props": [{"id": 204, "textures": ["Car.png"], "offsetY": 3.0, "zIndex": 0.4},
                                           {"id": 7, "textures": ["Box.png"], "offsetY": 3.0, "zIndex": 0.4}]})");
    std::vector<std::string> errors;
    const MapCatalog catalog = Load(root, errors);
    EXPECT_FLOAT_EQ(catalog.Find(204, false)->offsetY, 4.0f + TestCharacter().m_Transform.translation.y);
    EXPECT_FALSE(catalog.Find(204, false)->dynamicZ);
    EXPECT_FLOAT_EQ(catalog.Find(7, false)->offsetY, 4.0f);
    EXPECT_TRUE(catalog.Find(7, false)->dynamicZ);
}

TEST(MapCatalogTest, OddValuesAreErrorsNotCrashes) {
    FixtureRoot root("odd");
    root.Write("props.json", R"({"props": [
        {"id": 99999999999, "textures": ["A.png"]},
        {"id": 7, "textures": {"type": 5, "prefix": "Fire", "count": 3}},
        {"id": 8, "textures": {"type": "sequence", "prefix": "Fire", "count": 2000000000}},
        {"id": 9, "textures": ["B.png"]}]})");
    root.Write("tiles.json", R"({"tiles": [{"id": 1, "yOffset": 1e999}]})");   // valid to write, too big to read
    std::vector<std::string> errors;
    const MapCatalog catalog = Load(root, errors);
    const std::set<std::string> got(errors.begin(), errors.end());
    EXPECT_TRUE(got.count("props.json: entry 0: id: 99999999999 is too big")) << Join(errors);
    EXPECT_TRUE(got.count("props.json: prop 7: textures: must be a name, a list of names or "
                          "{\"type\": \"sequence\", \"prefix\", \"count\"}")) << Join(errors);
    EXPECT_TRUE(got.count("props.json: prop 8: textures: count must be from 1 to 1000")) << Join(errors);
    EXPECT_TRUE(std::any_of(errors.begin(), errors.end(), [](const auto& e) { return e.rfind("tiles.json: ", 0) == 0; }));
    EXPECT_NE(catalog.Find(9, false), nullptr);   // the rest is read
}

TEST(MapCatalogTest, AnNpcsLabelIsItsOpeningLine) {
    // The first entry that holds is said, so the opening line is the last one.
    const auto npc = nlohmann::json::parse(R"({"id": 1, "texture": "Chief", "dialogue": [
        {"if": [{"flag": "done"}], "lines": ["Case closed."]}, {"lines": ["Who are you?", "Never mind."]}]})");
    EXPECT_EQ(NpcOpeningLine(npc), "Who are you?");
    EXPECT_EQ(NpcOpeningLine(nlohmann::json::parse(R"({"dialogue": "porter"})")), "(dialogue porter)");
    for (const char* none : {R"({"id": 1})", R"({"dialogue": []})", R"({"dialogue": [3]})", R"({"dialogue": [{"lines": [4]}]})"})
        EXPECT_EQ(NpcOpeningLine(nlohmann::json::parse(none)), "") << none;
    std::vector<std::string> errors;
    const MapCatalog real = MapCatalog::Load(ResourcePaths::Root(), errors);
    EXPECT_EQ(real.Find(141, false)->label, "Exam office. Mind the mess, it's evidence.");
}

// A person's name is what the editor's list and hover call them; without one, their first words.
TEST(MapCatalogTest, ANameIsTheLabel) {
    Fixture f;
    f.Data("npcs.json", R"({"npcs": [{"id": 103, "name": "The Chief", "texture": "Chief", "dialogue": [{"lines": ["Sit."]}]},
                                     {"id": 104, "texture": "Chief", "dialogue": [{"lines": ["Hello."]}]}]})");
    std::vector<std::string> errors;
    const MapCatalog catalog = MapCatalog::Load(f.Root(), errors);
    EXPECT_TRUE(errors.empty());
    EXPECT_EQ(catalog.Find(103, false)->label, "The Chief");
    EXPECT_TRUE(catalog.Find(103, false)->talks);
    EXPECT_EQ(catalog.Find(104, false)->label, "Hello.");
}


TEST(MapCatalogTest, LightFieldErrorsNameField) {
    FixtureRoot root("lights");
    root.Write("props.json", R"({"props": [
        {"id": 7, "textures": ["Lamp.png"], "light": {"radius": 3, "color": [1, 0.8, 0.5], "intensity": 1.5, "flicker": 0.2},
         "particles": {"kind": "smoke", "rate": 5}},
        {"id": 8, "textures": ["Lamp.png"], "light": {"radius": 0, "colour": [1, 1, 1], "at": [0]}},
        {"id": 9, "light": 3, "particles": {"kind": "rain"}}]})");
    std::vector<std::string> errors;
    const MapCatalog catalog = Load(root, errors);
    EXPECT_EQ(errors, (std::vector<std::string>{
                          "props.json: prop 8: light: unknown field \"colour\" (radius, color, intensity, flicker, at)",
                          "props.json: prop 8: light.radius: expected a number from 0.25 to 32.0, got 0",
                          "props.json: prop 8: light.at: expected [x, y] in cells from the picture's middle, each from -32 to 32, got [0]",
                          "props.json: prop 9: light: expected {\"radius\": cells, \"color\": [r, g, b], \"intensity\", \"flicker\", \"at\"}, got 3",
                          "props.json: prop 9: particles.kind: expected \"smoke\" or \"dust\", got \"rain\"",
                      })) << Join(errors);
    const CatalogEntry* lamp = catalog.Find(7, false);
    ASSERT_NE(lamp, nullptr);
    ASSERT_TRUE(lamp->light);
    EXPECT_FLOAT_EQ(lamp->light->radius, 3.0f);
    EXPECT_FLOAT_EQ(lamp->light->intensity, 1.5f);
    ASSERT_TRUE(lamp->particles);
    EXPECT_EQ(lamp->particles->kind, ParticleSettings::Kind::SMOKE);
    ASSERT_TRUE(catalog.Find(8, false)->light);   // the entry and its light stay, with defaults where they were wrong
    EXPECT_FLOAT_EQ(catalog.Find(8, false)->light->radius, LightSource{}.radius);
}

TEST(MapCatalogTest, WhatTheGameNeedsOfAnItemAndAPatrolIsNamed) {
    FixtureRoot root("needed");
    root.Write("items.json", R"({"items": [{"id": 300, "texture": "a.png"}, {"id": 301, "name": "", "texture": "a.png"},
                                           {"id": 302, "name": 7, "texture": "a.png"}]})");
    root.Write("npcs.json", R"({"npcs": [{"id": 103, "texture": "Chief", "movement": {"type": "PATROL", "patrolPoints": [{"x": 1}, {"x": 1, "y": "x"}]}}]})");
    std::vector<std::string> errors;
    MapCatalog::Load(root.Root(), errors);
    for (const char* expected : {"items.json: item 300: name: missing", "items.json: item 301: name: missing",
                                 "items.json: item 302: name: must be text", "npcs.json: NPC 103: movement.patrolPoints[0].y: missing",
                                 "npcs.json: NPC 103: movement.patrolPoints[1].y: must be a whole number"})
        EXPECT_EQ(std::count(errors.begin(), errors.end(), expected), 1) << expected;
}
