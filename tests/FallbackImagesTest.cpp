// Images a game's folder doesn't have, read from the folder its assets-from.txt names.
#include "FallbackImages.hpp"
#include "MapFixture.hpp"

#include <fstream>

namespace fs = std::filesystem;

namespace {

class FallbackImagesTest : public ::testing::Test {
protected:
    void SetUp() override {
        base = fs::temp_directory_path() / "rpgengine_fallback";
        fs::remove_all(base);
        fs::create_directories(base / "game" / "Resources");
        fs::create_directories(base / "main" / "Resources");
        root = (base / "game" / "Resources").generic_u8string();
        main = (base / "main" / "Resources").generic_u8string();
    }
    void TearDown() override { fs::remove_all(base); }
    void AssetsFrom(const std::string& text) { std::ofstream(fs::u8path(root) / "assets-from.txt") << text; }
    // The images go through a FakeImages that this object keeps.
    FallbackImages Images() {
        auto fake = std::make_unique<FakeImages>();
        images = fake.get();
        return FallbackImages(root, std::move(fake));
    }
    fs::path base;
    std::string root, main;
    FakeImages* images = nullptr;
};

}  // namespace

TEST_F(FallbackImagesTest, MissingImagesComeFromTheFallback) {
    AssetsFrom("../../main/Resources\n");
    FallbackImages fallback = Images();
    images->sizes[main + "/tiles/Grass1.png"] = {64, 64};   // only the main game has it
    images->sizes[root + "/props/Box.png"] = {32, 32};      // the game's own
    images->sizes[main + "/props/Box.png"] = {16, 16};      // ... wins over the main game's

    const LoadedImage& grass = fallback.Load(root + "/tiles/Grass1.png");
    EXPECT_TRUE(grass.ok);
    EXPECT_EQ(grass.rgba.w, 64);
    EXPECT_EQ(fallback.Load(root + "/props/Box.png").rgba.w, 32);
    EXPECT_TRUE(fallback.Load(root + "/props/Nowhere.png").missing);   // in neither
    EXPECT_TRUE(fallback.Load(main + "/tiles/Grass1.png").ok);         // a path outside the root is read as it is
    EXPECT_EQ(fallback.From(), main);
}

TEST_F(FallbackImagesTest, NoFallbackFileMeansMissing) {
    FallbackImages fallback = Images();
    images->sizes[main + "/tiles/Grass1.png"] = {64, 64};
    EXPECT_TRUE(fallback.Load(root + "/tiles/Grass1.png").missing);
    EXPECT_EQ(fallback.From(), "");

    AssetsFrom("../../nowhere/Resources\n");   // a folder that isn't there is no fallback
    FallbackImages none = Images();
    EXPECT_EQ(none.From(), "");
}
