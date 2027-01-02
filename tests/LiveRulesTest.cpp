// The studio's rules keep up with the files: an ending or a flag made a moment ago is in the
// forms' lists, and a half-typed file changes nothing.
#include "ContentTools.hpp"
#include "LiveRules.hpp"
#include "MapEditPanel.hpp"
#include "MapViewerModel.hpp"
#include "ResourcePaths.hpp"
#include "TestHelpers.hpp"

#include <gtest/gtest.h>
#include <imgui.h>

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;
using json = nlohmann::json;

namespace {

bool Has(const std::vector<std::string>& list, const std::string& name) { return std::find(list.begin(), list.end(), name) != list.end(); }

// A copy of the game's data and maps.
class LiveRulesTest : public ::testing::Test {
protected:
    void SetUp() override {
        InitDatabasesOnce();
        const std::string real = ResourcePaths::Root();
        m_Dir = fs::temp_directory_path() / ("rpgengine_live_rules_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        fs::create_directories(m_Dir);
        for (const char* folder : {"data", "maps"}) fs::copy(fs::u8path(real) / folder, m_Dir / folder, fs::copy_options::recursive);
        std::ofstream(m_Dir / "assets-from.txt") << real << "\n";
        m_Real = ResourcePaths::Detail::UseRoot(m_Dir.generic_u8string());
    }
    void TearDown() override {
        ResourcePaths::Detail::UseRoot(m_Real);
        ItemDatabase::Load(ResourcePath("/data/items.json"));   // the copy's was loaded
        std::error_code ec;
        fs::remove_all(m_Dir, ec);
    }
    std::string Root() const { return m_Dir.generic_u8string(); }
    json Read(const std::string& file) const {
        std::ifstream in(m_Dir / "data" / file);
        return json::parse(in);
    }
    void Write(const std::string& file, const std::string& text) const { std::ofstream(m_Dir / "data" / file, std::ios::binary) << text; }
    void AddEnding() {
        json story = Read("story.json");
        story["endings"] = {{{"id", "gone"}, {"title", "Gone"}, {"pages", {{{"lines", {"Gone."}}}}}}};
        Write("story.json", story.dump(1));
    }

private:
    fs::path m_Dir;
    std::string m_Real;
};

}  // namespace

TEST_F(LiveRulesTest, AreMadeAgainWhenAFileTheyAreReadFromChanges) {
    LiveRules live(Root());
    EXPECT_FALSE(live.Poll());
    EXPECT_FALSE(Has(live.Get().Get().Names("ending"), "gone"));
    AddEnding();
    EXPECT_TRUE(live.Poll());
    EXPECT_FALSE(live.Poll());
    EXPECT_TRUE(Has(live.Get().Get().Names("ending"), "gone"));

    json items = Read("items.json");
    items["items"].push_back({{"id", 260}, {"name", "Coin"}, {"category", "GENERAL"}, {"texture", "Axe_Item.png"}});
    Write("items.json", items.dump(1));
    EXPECT_TRUE(live.Poll());
    EXPECT_TRUE(Has(live.Get().Get().Names("item"), "Coin"));

    Write("npcs.json", Read("npcs.json").dump(2));   // nothing in it is a rule's
    EXPECT_FALSE(live.Poll());
}

TEST_F(LiveRulesTest, StayWhileAFileIsHalfTyped) {
    AddEnding();
    LiveRules live(Root());
    const auto* rules = &live.Get();
    for (const char* file : {"story.json", "dialogues.json", "items.json"}) {
        SCOPED_TRACE(file);
        const std::string whole = Read(file).dump(1);
        Write(file, whole.substr(0, whole.size() / 2));
        EXPECT_FALSE(live.Poll());
        EXPECT_EQ(&live.Get(), rules);
        EXPECT_TRUE(Has(live.Get().Get().Names("ending"), "gone"));
        EXPECT_EQ(LiveRules::Broken(Root()).rfind(std::string(file) + " isn't valid JSON (line ", 0), 0u) << LiveRules::Broken(Root());
        EXPECT_EQ(LiveRules::Broken(Root(), {file}), "");
        Write(file, whole);
        EXPECT_TRUE(live.Poll());
        rules = &live.Get();
    }
}

// What the map panel and the person window keep of the rules goes with them.
TEST_F(LiveRulesTest, ThePersonWindowTakesTheNewOnes) {
    json npcs = Read("npcs.json");
    npcs["npcs"][0]["then"] = {{{"ending", "gone"}}};
    const int id = npcs["npcs"][0]["id"];
    Write("npcs.json", npcs.dump(1));
    ImGuiContext* imgui = ImGui::CreateContext();
    ImGui::GetIO().DisplaySize = ImVec2(1280, 720);
    ImGui::GetIO().IniFilename = nullptr;
    unsigned char* pixels = nullptr;
    int w = 0, h = 0;
    ImGui::GetIO().Fonts->GetTexDataAsRGBA32(&pixels, &w, &h);
    {
        LiveRules live(Root());
        MapViewerModel model(Root(), Root() + "/mapview");
        ASSERT_TRUE(model.Open(ContentTools::MapNames(Root()).front()));
        MapEditPanel panel;
        panel.UseGame(&live.Get());
        panel.OpenPerson(id);
        const auto frame = [&] {
            ImGui::GetIO().DeltaTime = 1.0f / 60;
            ImGui::NewFrame();
            panel.DrawForms(model);
            ImGui::EndFrame();
        };
        frame();
        ASSERT_EQ(panel.Person().Problems().size(), 1u);   // no ending "gone" in story.json
        EXPECT_NE(panel.Person().Problems()[0].find("gone"), std::string::npos) << panel.Person().Problems()[0];
        EXPECT_FALSE(Has(panel.Flags(model), "brand_new"));

        AddEnding();
        json dialogues = Read("dialogues.json");
        dialogues["dialogues"].push_back({{"id", "new_one"}, {"start", "a"}, {"nodes", {{"a", {{"lines", {"Hm."}}, {"then", {{{"set_flag", "brand_new"}}}}}}}}});
        Write("dialogues.json", dialogues.dump(1));
        ASSERT_TRUE(live.Poll());
        panel.UseGame(&live.Get());
        frame();
        EXPECT_EQ(panel.Person().Problems(), std::vector<std::string>{});
        EXPECT_TRUE(Has(panel.Flags(model), "brand_new"));
        EXPECT_TRUE(Has(live.Get().Get().Names("dialogue"), "new_one"));
    }
    ImGui::DestroyContext(imgui);
}
