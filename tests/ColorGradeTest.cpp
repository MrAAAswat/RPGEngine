// The colour grade's settings and maths (the GL pass itself needs a window).
#include "ColorGrade.hpp"
#include "Lighting.hpp"
#include "TestHelpers.hpp"

using json = nlohmann::json;

namespace {
ColorGrade Parse(const std::string& text, std::vector<std::string>& errors) {
    return ColorGrade::Parse(json::parse(text), "display.json: colorGrade", errors);
}
}  // namespace

TEST(ColorGradeTest, ParsesNoir) {
    std::vector<std::string> errors;
    const auto g = Parse(R"({"mode": "noir", "contrast": 1, "black": 0.1, "white": 0.9,
                             "tint": [1, 0.5, 0.25], "vignette": 0.4})", errors);
    EXPECT_TRUE(errors.empty());
    EXPECT_EQ(g.mode, ColorGrade::Mode::NOIR);
    EXPECT_FLOAT_EQ(g.contrast, 1.0f);
    EXPECT_FLOAT_EQ(g.tint[2], 0.25f);
    EXPECT_FLOAT_EQ(g.vignette, 0.4f);
}

TEST(ColorGradeTest, ProblemsNameTheFieldAndKeepDefaults) {
    std::vector<std::string> errors;
    const auto g = Parse(R"({"mode": "sepia", "contrast": 2, "tint": [1, 1], "glow": 1})", errors);
    EXPECT_EQ(errors, (std::vector<std::string>{
                          "display.json: colorGrade: unknown field \"glow\" (mode, contrast, black, white, tint, vignette)",
                          "display.json: colorGrade.mode: expected \"none\" or \"noir\", got \"sepia\"",
                          "display.json: colorGrade.contrast: expected a number from 0.0 to 1.0, got 2",
                          "display.json: colorGrade.tint: expected [r, g, b] with each from 0 to 1, got [1,1]",
                      }));
    EXPECT_EQ(g.mode, ColorGrade::Mode::NONE);
    EXPECT_FLOAT_EQ(g.contrast, ColorGrade{}.contrast);

    errors.clear();
    Parse(R"({"black": 0.8, "white": 0.2})", errors);
    EXPECT_EQ(errors, std::vector<std::string>{"display.json: colorGrade: black must be below white"});
}

TEST(ColorGradeTest, GrayKeepsTheOrderOfBrightnessWithinBlackAndWhite) {
    ColorGrade g;
    g.black = 0.1f;
    g.white = 0.9f;
    EXPECT_FLOAT_EQ(g.Gray(0, 0, 0), 0.1f);
    EXPECT_FLOAT_EQ(g.Gray(1, 1, 1), 0.9f);
    EXPECT_LT(g.Gray(0, 0, 1), g.Gray(1, 0, 0));   // blue reads darker than red
    EXPECT_LT(g.Gray(1, 0, 0), g.Gray(0, 1, 0));   // and red than green
    g.contrast = 1;
    const float dark = g.Gray(0.25f, 0.25f, 0.25f);
    g.contrast = 0;
    EXPECT_LT(dark, g.Gray(0.25f, 0.25f, 0.25f));   // contrast deepens shadows
}

TEST(ColorGradeTest, TheGamesDisplayJsonIsValid) {
    std::vector<std::string> errors;
    const auto g = ColorGrade::Load(ResourcePath("/data/display.json"), errors);
    for (const auto& e : errors) ADD_FAILURE() << e;
    EXPECT_EQ(g.mode, ColorGrade::Mode::NOIR);
}


TEST(ColorGradeTest, LightingParse) {
    std::vector<std::string> errors;
    // No "lighting", or "mode": "off": no map is lit.
    EXPECT_FALSE(Lighting::FromDisplay(json::parse(R"({"colorGrade": {"mode": "noir"}})"), errors).For("Cellar"));
    EXPECT_FALSE(Lighting::FromDisplay(json::parse(R"({"lighting": {"mode": "off"}})"), errors).For("Cellar"));
    EXPECT_TRUE(errors.empty());

    // Without "maps" every map is lit; with it, only those, each with the defaults or its own.
    const Lighting every = Lighting::Parse(json::parse(R"({"ambient": 0.3, "color": [1, 0.5, 0.5]})"), "l", errors);
    ASSERT_TRUE(every.For("Anything"));
    EXPECT_FLOAT_EQ(every.For("Anything")->level, 0.3f);
    EXPECT_FLOAT_EQ(every.For("Anything")->color[1], 0.5f);
    const Lighting some = Lighting::Parse(
        json::parse(R"({"mode": "on", "ambient": 0.3, "maps": {"Cellar": {}, "Cave": {"ambient": 0.1}}})"), "l", errors);
    EXPECT_TRUE(errors.empty());
    EXPECT_FALSE(some.For("Town"));
    EXPECT_FLOAT_EQ(some.For("Cellar")->level, 0.3f);
    EXPECT_FLOAT_EQ(some.For("Cave")->level, 0.1f);

    // Problems name the field, which keeps its default.
    const Lighting bad = Lighting::Parse(
        json::parse(R"({"mode": "dim", "ambient": 2, "glow": 1, "maps": {"Cave": {"color": [1, 1]}, "Pit": 3}})"),
        "display.json: lighting", errors);
    EXPECT_EQ(errors, (std::vector<std::string>{
                          "display.json: lighting: unknown field \"glow\" (mode, ambient, color, maps)",
                          "display.json: lighting.mode: expected \"on\" or \"off\", got \"dim\"",
                          "display.json: lighting.ambient: expected a number from 0.0 to 1.0, got 2",
                          "display.json: lighting.maps.Cave.color: expected [r, g, b] with each from 0 to 1, got [1,1]",
                          "display.json: lighting.maps.Pit: expected {} or {\"ambient\": ..., \"color\": [r, g, b]}, got 3",
                      }));
    EXPECT_FALSE(bad.For("Cave"));   // a mode that isn't known leaves it off
    EXPECT_FLOAT_EQ(bad.ambient.level, Ambient{}.level);
}
