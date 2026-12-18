// PngIO: loading and saving PNGs without a window, and spotting images the
// game can't draw.
//
// The fixtures in tests/fixtures/png were made with Pillow:
//   Image.new("L", (5, 5), 128).save("gray8.png")
//   Image.new("RGB", (5, 5), (10, 20, 30)).save("rgb5.png")
//   Image.new("RGB", (4, 4), (10, 20, 30)).save("rgb4.png")
//   Image.new("RGBA", (5, 5), (10, 20, 30, 255)).save("rgba5.png")
#include "PngIO.hpp"
#include "Core/TextureUtils.hpp"

#include <gtest/gtest.h>
#include <filesystem>
#include <fstream>
#include <string>

namespace fs = std::filesystem;

namespace {
std::string Fixture(const std::string& name) {
    return std::string(RPGENGINE_SOURCE_DIR) + "/tests/fixtures/png/" + name;
}

std::string TempPng(const std::string& name) {
    const fs::path dir = fs::temp_directory_path() / "rpgengine_pngio_test";
    fs::create_directories(dir);
    return (dir / name).u8string();
}

Rgba Sample() {   // 3x2, every pixel different, opaque
    Rgba img = Rgba::Blank(3, 2);
    img.px = {0xFFFF0000, 0xFF00FF00, 0xFF0000FF, 0xFF102030, 0xFFFFFFFF, 0xFF000000};
    return img;
}
}  // namespace

TEST(PngIOTest, RoundTripInTempDir) {
    const std::string path = TempPng("roundtrip.png");
    std::string error;
    ASSERT_TRUE(PngIO::SavePng(Sample(), path, error)) << error;
    EXPECT_FALSE(fs::exists(path + ".tmp"));

    PngIO io;
    const LoadedImage& img = io.Load(path);
    ASSERT_TRUE(img.ok) << img.problem;
    EXPECT_EQ(img.rgba.w, 3);
    EXPECT_EQ(img.rgba.h, 2);
    EXPECT_EQ(img.rgba.px, Sample().px);
}

TEST(PngIOTest, SaveReplacesExistingFile) {
    const std::string path = TempPng("replace.png");
    std::string error;
    ASSERT_TRUE(PngIO::SavePng(Rgba::Blank(2, 2, 0xFF000000), path, error)) << error;
    ASSERT_TRUE(PngIO::SavePng(Sample(), path, error)) << error;
    EXPECT_FALSE(fs::exists(path + ".tmp"));
    PngIO io;
    EXPECT_EQ(io.Load(path).rgba.px, Sample().px);
}

TEST(PngIOTest, FixturesGiveTheExpectedProblems) {
    PngIO io;
    const LoadedImage& gray = io.Load(Fixture("gray8.png"));
    EXPECT_EQ(gray.problem, "grayscale PNG: the game can't draw it (save it as RGB or RGBA)");
    const LoadedImage& rgb5 = io.Load(Fixture("rgb5.png"));
    EXPECT_EQ(rgb5.problem, "RGB PNG 5 px wide: rows would be skewed in the game (save it with an alpha channel)");
    EXPECT_EQ(io.Load(Fixture("rgb4.png")).problem, "");
    EXPECT_EQ(io.Load(Fixture("rgba5.png")).problem, "");

    // A problem image still loads, so the preview can draw it and mark it.
    EXPECT_TRUE(rgb5.ok);
    EXPECT_EQ(rgb5.rgba.w, 5);
    EXPECT_EQ(rgb5.rgba.At(0, 0), 0xFF0A141Eu);
}

TEST(PngIOTest, FormatTableMatchesPtsd) {
    const uint32_t formats[] = {
        SDL_PIXELFORMAT_INDEX1LSB, SDL_PIXELFORMAT_INDEX1MSB, SDL_PIXELFORMAT_INDEX4LSB,
        SDL_PIXELFORMAT_INDEX4MSB, SDL_PIXELFORMAT_INDEX8,    SDL_PIXELFORMAT_RGB332,
        SDL_PIXELFORMAT_XRGB4444,  SDL_PIXELFORMAT_XBGR4444,  SDL_PIXELFORMAT_XRGB1555,
        SDL_PIXELFORMAT_XBGR1555,  SDL_PIXELFORMAT_ARGB4444,  SDL_PIXELFORMAT_RGBA4444,
        SDL_PIXELFORMAT_ABGR4444,  SDL_PIXELFORMAT_BGRA4444,  SDL_PIXELFORMAT_ARGB1555,
        SDL_PIXELFORMAT_RGBA5551,  SDL_PIXELFORMAT_ABGR1555,  SDL_PIXELFORMAT_BGRA5551,
        SDL_PIXELFORMAT_RGB565,    SDL_PIXELFORMAT_BGR565,    SDL_PIXELFORMAT_RGB24,
        SDL_PIXELFORMAT_BGR24,     SDL_PIXELFORMAT_XRGB8888,  SDL_PIXELFORMAT_RGBX8888,
        SDL_PIXELFORMAT_XBGR8888,  SDL_PIXELFORMAT_BGRX8888,  SDL_PIXELFORMAT_ARGB8888,
        SDL_PIXELFORMAT_RGBA8888,  SDL_PIXELFORMAT_ABGR8888,  SDL_PIXELFORMAT_BGRA8888,
        SDL_PIXELFORMAT_ARGB2101010};
    for (uint32_t f : formats)
        EXPECT_EQ(PngIO::GameCanDraw(f, 4).empty(), Core::SdlFormatToGlFormat(f) != -1)
            << SDL_GetPixelFormatName(f);
}

TEST(PngIOTest, SkewOnlyForRgbRowsThatArentMultiplesOf4) {
    EXPECT_EQ(PngIO::GameCanDraw(SDL_PIXELFORMAT_RGB24, 4), "");
    EXPECT_NE(PngIO::GameCanDraw(SDL_PIXELFORMAT_RGB24, 5), "");
    EXPECT_NE(PngIO::GameCanDraw(SDL_PIXELFORMAT_BGR24, 7), "");
    EXPECT_EQ(PngIO::GameCanDraw(SDL_PIXELFORMAT_ABGR8888, 5), "");
}

TEST(PngIOTest, MissingFileIsAProblemNotACrash) {
    PngIO io;
    const std::string path = TempPng("does_not_exist.png");
    const LoadedImage& img = io.Load(path);
    EXPECT_FALSE(img.ok);
    EXPECT_NE(img.problem.find(path), std::string::npos) << img.problem;
}

TEST(PngIOTest, CacheReloadsAChangedFile) {
    const std::string path = TempPng("changes.png");
    std::string error;
    ASSERT_TRUE(PngIO::SavePng(Rgba::Blank(1, 1, 0xFF000000), path, error)) << error;
    PngIO io;
    EXPECT_EQ(io.Load(path).rgba.At(0, 0), 0xFF000000u);
    ASSERT_TRUE(PngIO::SavePng(Rgba::Blank(1, 1, 0xFFFFFFFF), path, error)) << error;
    fs::last_write_time(path, fs::last_write_time(path) + std::chrono::seconds(2));
    EXPECT_EQ(io.Load(path).rgba.At(0, 0), 0xFFFFFFFFu);
}

TEST(PngIOTest, NewestMtimeIgnoresMissingFiles) {
    const std::string a = TempPng("old.png"), b = TempPng("new.png");
    std::string error;
    ASSERT_TRUE(PngIO::SavePng(Sample(), a, error));
    ASSERT_TRUE(PngIO::SavePng(Sample(), b, error));
    fs::last_write_time(b, fs::last_write_time(a) + std::chrono::seconds(5));
    EXPECT_EQ(PngIO::NewestMtime({a, b, TempPng("missing.png")}), fs::last_write_time(b));
}

TEST(PngIOTest, ACorruptFileIsNotMissing) {
    const std::string path = testing::TempDir() + "corrupt.png";
    std::ofstream(path, std::ios::binary) << "not an image";
    PngIO images;
    EXPECT_FALSE(images.Load(path).ok);
    EXPECT_FALSE(images.Load(path).missing);
    EXPECT_FALSE(images.Load(testing::TempDir() + "nosuch.png").ok);
    EXPECT_TRUE(images.Load(testing::TempDir() + "nosuch.png").missing);
}
