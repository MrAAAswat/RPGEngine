// The editor's fonts get letters from the system's only when some text needs them.
#include "SystemFont.hpp"

#include <gtest/gtest.h>
#include <imgui.h>

namespace {

class SystemFontTest : public ::testing::Test {
protected:
    void SetUp() override {
        m_ImGui = ImGui::CreateContext();
        atlas = ImGui::GetIO().Fonts;
        atlas->AddFontDefault();
        ImFontConfig config;
        config.SizePixels = 26;   // a second one, as the story view's
        atlas->AddFontDefault(&config);
        atlas->Build();
    }
    void TearDown() override { ImGui::DestroyContext(m_ImGui); }
    bool Has(int font, unsigned int letter) const { return atlas->Fonts[font]->FindGlyphNoFallback(static_cast<ImWchar>(letter)) != nullptr; }

    ImFontAtlas* atlas = nullptr;
    SystemFont letters;

private:
    ImGuiContext* m_ImGui = nullptr;
};

}  // namespace

TEST_F(SystemFontTest, TextTheFontsHaveChangesNothing) {
    const ImFontGlyph* a = atlas->Fonts[0]->FindGlyph('a');
    EXPECT_FALSE(letters.Add("Two Rooms, 12:30 \"Café\"\n\xff"));   // also what isn't UTF-8
    EXPECT_EQ(atlas->ConfigData.Size, 2);
    EXPECT_EQ(atlas->Fonts[0]->FindGlyph('a'), a);   // not made again
}

TEST_F(SystemFontTest, MissingLettersAreAddedToEveryFontAndTheOthersStay) {
    const ImFontGlyph a = *atlas->Fonts[0]->FindGlyph('a');
    const float height = atlas->Fonts[0]->FontSize, ascent = atlas->Fonts[0]->Ascent;
    letters.Add("案件");
    if (atlas->ConfigData.Size == 2) GTEST_SKIP() << "this system has none of the fonts it looks for";
    if (!Has(0, 0x6848)) GTEST_SKIP() << "none of this system's fonts has Chinese letters";
    EXPECT_TRUE(Has(1, 0x6848));
    EXPECT_FALSE(Has(0, 0x4EBA));
    const int files = atlas->ConfigData.Size;
    EXPECT_TRUE(letters.Add("人"));   // one more later, from the files that are open
    EXPECT_TRUE(Has(0, 0x4EBA));
    EXPECT_TRUE(Has(0, 0x4EF6));
    EXPECT_EQ(atlas->ConfigData.Size, files);
    EXPECT_FALSE(letters.Add("人案件"));
    const ImFontGlyph now = *atlas->Fonts[0]->FindGlyph('a');   // plain text is drawn as before
    EXPECT_EQ(now.AdvanceX, a.AdvanceX);
    EXPECT_EQ(now.X0, a.X0);
    EXPECT_EQ(now.Y0, a.Y0);
    EXPECT_EQ(now.X1, a.X1);
    EXPECT_EQ(now.Y1, a.Y1);
    EXPECT_EQ(atlas->Fonts[0]->FontSize, height);
    EXPECT_EQ(atlas->Fonts[0]->Ascent, ascent);
}
