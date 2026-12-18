// Adding props and tiles to the JSON files without disturbing the rest.
#include "AssetRegistry.hpp"
#include "MapFixture.hpp"
#include "MapLayout.hpp"
#include "ResourcePaths.hpp"
#include "SafeFile.hpp"

#include <algorithm>

using nlohmann::json;

namespace {

class AssetRegistryTest : public ::testing::Test {
protected:
    void SetUp() override {
        f.images.sizes[f.Root() + "/props/Lamp.png"] = {16, 32};
        f.images.sizes[f.Root() + "/tiles/Wood.png"] = {16, 16};
        f.images.sizes[f.Root() + "/tiles/Big.png"] = {32, 16};
        f.WritePngs();
        Reload();
    }
    void Reload() {
        std::vector<std::string> errors;
        f.catalog = MapCatalog::Load(f.Root(), errors);
        EXPECT_TRUE(errors.empty()) << errors[0];
    }
    std::string Problem(const AssetForm& form) { return AssetRegistry::Problem(form, f.catalog, f.images); }
    // Writes the form into the fixture's file and reads the catalog again.
    void Save(const AssetForm& form) {
        const std::string path = f.Root() + (form.ground ? "/data/tiles.json" : "/data/props.json");
        std::string text, out, error;
        ASSERT_TRUE(SafeFile::Read(path, text));
        ASSERT_TRUE(AssetRegistry::Write(text, form, out, error)) << error;
        f.Data(form.ground ? "tiles.json" : "props.json", out);
        Reload();
    }
    static AssetForm Lamp() { return {false, 600, "Lamp.png", "LAMP", AssetForm::SOLID, 2, -3}; }
    Fixture f;
};

}  // namespace

TEST_F(AssetRegistryTest, UnusedImagesComeFirst) {
    const auto props = AssetRegistry::Images(f.catalog, false);
    std::vector<std::string> names;
    for (const auto& i : props) names.push_back(i.name + (i.used ? " used" : ""));
    EXPECT_EQ(names, (std::vector<std::string>{"Lamp.png", "Box.png used", "Card.png used", "Tower.png used"}));   // an item shows Card
    EXPECT_EQ(AssetRegistry::Images(f.catalog, true).size(), 3u);
}

TEST_F(AssetRegistryTest, IdsStartAt600) {
    EXPECT_EQ(AssetRegistry::FreeId(f.catalog, false), 600);
    Save(Lamp());
    EXPECT_EQ(AssetRegistry::FreeId(f.catalog, false), 601);
    EXPECT_EQ(AssetRegistry::FreeId(f.catalog, true), 600);   // tiles have their own ids
    std::string all = R"({"tiles": [)";
    for (int id = 600; id <= 899; ++id) all += (id > 600 ? "," : "") + (R"({"id": )" + std::to_string(id) + "}");
    f.Data("tiles.json", all + "]}");
    Reload();
    EXPECT_EQ(AssetRegistry::FreeId(f.catalog, true), 0);
}

TEST_F(AssetRegistryTest, ProblemsAreNamed) {
    AssetForm form = Lamp();
    form.id = 0;
    EXPECT_EQ(Problem(form), "");
    form.name = "  ";
    EXPECT_NE(Problem(form).find("name"), std::string::npos);
    form.name = "box";   // prop 7 is BOX
    EXPECT_NE(Problem(form).find("7"), std::string::npos) << Problem(form);
    form = Lamp();
    form.image = "";
    EXPECT_NE(Problem(form).find("picture"), std::string::npos);
    form.image = "Nope.png";
    EXPECT_NE(Problem(form), "");
    form.image = "Lamp.png";
    f.images.problems[f.Root() + "/props/Lamp.png"] = "8-bit palette";
    EXPECT_NE(Problem(form).find("palette"), std::string::npos);
}

TEST_F(AssetRegistryTest, ATileIsOneCellBig) {
    AssetForm tile{true, 0, "Wood.png", "", AssetForm::FLAT, 0, 0};
    EXPECT_EQ(Problem(tile), "");
    tile.image = "Big.png";
    EXPECT_NE(Problem(tile).find("16 x 16"), std::string::npos) << Problem(tile);
}

TEST_F(AssetRegistryTest, AnAddedPropIsDrawnWhereTheFormSaid) {
    Save(Lamp());
    const CatalogEntry* e = f.catalog.Find(600, false);
    ASSERT_TRUE(e);
    EXPECT_EQ(e->label, "LAMP");
    EXPECT_EQ(e->images, (std::vector<std::string>{f.Root() + "/props/Lamp.png"}));
    EXPECT_FALSE(e->walkable);
    EXPECT_TRUE(e->dynamicZ);
    EXPECT_FLOAT_EQ(e->baseZ, 0.8f);
    EXPECT_FLOAT_EQ(e->offsetX, 2 * GameConfig::SCALE);
    EXPECT_FLOAT_EQ(e->offsetY, -3 * GameConfig::SCALE);
}

TEST_F(AssetRegistryTest, TheKindsDiffer) {
    AssetForm form = Lamp();
    form.kind = AssetForm::FLAT;
    Save(form);
    EXPECT_TRUE(f.catalog.Find(600, false)->walkable);
    EXPECT_FALSE(f.catalog.Find(600, false)->dynamicZ);
    EXPECT_FLOAT_EQ(f.catalog.Find(600, false)->baseZ, 0.3f);
    form.kind = AssetForm::WALK_THROUGH;
    Save(form);
    EXPECT_TRUE(f.catalog.Find(600, false)->walkable);
    EXPECT_TRUE(f.catalog.Find(600, false)->dynamicZ);
    Save({true, 600, "Wood.png", "", AssetForm::SOLID, 0, 0});
    EXPECT_FALSE(f.catalog.Find(600, true)->walkable);
    Save({true, 601, "Wood.png", "", AssetForm::FLAT, 0, 0});
    EXPECT_TRUE(f.catalog.Find(601, true)->walkable);
}

TEST_F(AssetRegistryTest, TheFormOfAnEntryIsWhatWasSaved) {
    for (const auto kind : {AssetForm::FLAT, AssetForm::SOLID, AssetForm::WALK_THROUGH}) {
        AssetForm form = Lamp();
        form.kind = kind;
        Save(form);
        const CatalogEntry& e = *f.catalog.Find(600, false);
        EXPECT_TRUE(AssetRegistry::CanChange(e));
        const AssetForm back = AssetRegistry::FormOf(e);
        EXPECT_EQ(back.id, 600);
        EXPECT_EQ(back.image, "Lamp.png");
        EXPECT_EQ(back.name, "LAMP");
        EXPECT_EQ(back.kind, kind);
        EXPECT_EQ(back.right, 2);
        EXPECT_EQ(back.up, -3);
        EXPECT_EQ(Problem(back), "");   // its own name is not taken
    }
    EXPECT_FALSE(AssetRegistry::CanChange(*f.catalog.Find(7, false)));
    Save({true, 600, "Wood.png", "", AssetForm::SOLID, 0, 0});
    EXPECT_TRUE(AssetRegistry::FormOf(*f.catalog.Find(600, true)).ground);
    EXPECT_EQ(AssetRegistry::FormOf(*f.catalog.Find(600, true)).kind, AssetForm::SOLID);
}

TEST_F(AssetRegistryTest, ChangingKeepsOtherFieldsAndEntries) {
    const std::string text = "{\r\n  \"props\": [\r\n"
                             "    {\"id\": 7, \"comment\": \"a } ] \\\" b\"},\r\n"
                             "    {\"id\": 600, \"comment\": \"OLD\", \"textures\": [\"Box.png\"], \"frameDelay\": 8}\r\n  ]\r\n}";
    std::string out, error;
    ASSERT_TRUE(AssetRegistry::Write(text, Lamp(), out, error)) << error;
    const json list = json::parse(out)["props"];
    ASSERT_EQ(list.size(), 2u);
    EXPECT_EQ(list[1]["comment"], "LAMP");
    EXPECT_EQ(list[1]["frameDelay"], 8);
    const std::string start = text.substr(0, text.find("{\"id\": 600"));
    EXPECT_EQ(out.substr(0, start.size()), start);
    EXPECT_EQ(out.substr(out.size() - 8), text.substr(text.size() - 8));
    EXPECT_EQ(std::count(out.begin(), out.end(), '\n'), std::count(out.begin(), out.end(), '\r'));
}

TEST_F(AssetRegistryTest, TheFirstEntryOfAnEmptyList) {
    std::string out, error;
    ASSERT_TRUE(AssetRegistry::Write("{\"props\": []}", Lamp(), out, error)) << error;
    EXPECT_EQ(json::parse(out)["props"].size(), 1u);
}

TEST_F(AssetRegistryTest, AFileThatIsNotTheListIsLeftAlone) {
    std::string out, error;
    for (const char* bad : {"", "{", "[]", "{\"items\": []}", "{\"props\": {}}", "{\"props\": [1]"}) {
        error.clear();
        EXPECT_FALSE(AssetRegistry::Write(bad, Lamp(), out, error)) << bad;
        EXPECT_NE(error, "") << bad;
    }
}

TEST_F(AssetRegistryTest, TheRealFilesOnlyGrow) {
    for (const bool ground : {false, true}) {
        std::string text, out, error;
        ASSERT_TRUE(SafeFile::Read(ResourcePath(ground ? "/data/tiles.json" : "/data/props.json"), text));
        const AssetForm form{ground, 899, "x.png", "X \"quoted\"", AssetForm::FLAT, 0, 0};
        ASSERT_TRUE(AssetRegistry::Write(text, form, out, error)) << error;
        // The old text is all there: what comes before the new entry, and what comes after.
        const size_t same = static_cast<size_t>(std::mismatch(text.begin(), text.end(), out.begin(), out.end()).first - text.begin());
        EXPECT_EQ(out.substr(out.size() - (text.size() - same)), text.substr(same));
        const char* key = ground ? "tiles" : "props";
        EXPECT_EQ(json::parse(out)[key].size(), json::parse(text)[key].size() + 1);
    }
}

// Tiles and flat props would flicker if a tile could be drawn over them.
TEST_F(AssetRegistryTest, FlatPropsLieAboveEveryRealTile) {
    std::vector<std::string> errors;
    const MapCatalog real = MapCatalog::Load(ResourcePaths::Root(), errors);
    AssetForm form = Lamp();
    form.kind = AssetForm::FLAT;
    Save(form);
    for (const auto& e : real.Entries()) {
        if (e.kind != EntryKind::TILE) continue;
        EXPECT_LT(e.baseZ, f.catalog.Find(600, false)->baseZ) << e.id;
    }
}
