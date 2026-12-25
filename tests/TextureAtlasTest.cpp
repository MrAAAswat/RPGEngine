// The map's pictures on atlas pages (phase 36): every game's sprites fit, edges are
// repeated around each picture, a picture too big is named, and the texel the map's shader
// reads is the one GL_NEAREST picks on the picture's own texture.
#include "TextureAtlas.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <set>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace {

// A PNG's size from its header (IHDR: width and height, big-endian, at bytes 16 and 20).
bool PngSize(const fs::path& file, int& width, int& height) {
    std::ifstream in(file, std::ios::binary);
    unsigned char header[24];
    if (!in.read(reinterpret_cast<char*>(header), sizeof(header))) return false;
    auto word = [&](int at) { return (header[at] << 24) | (header[at + 1] << 16) | (header[at + 2] << 8) | header[at + 3]; };
    width = word(16);
    height = word(20);
    return header[1] == 'P' && header[2] == 'N' && header[3] == 'G';
}

// What a game's map draws: its sprite folders' pictures.
std::vector<TextureAtlas::Image> SpritesOf(const std::string& root) {
    std::vector<TextureAtlas::Image> images;
    std::set<std::string> seen;
    for (const char* folder : {"tiles", "props", "npcs", "items", "player"}) {
        const fs::path dir = fs::u8path(root) / folder;
        if (!fs::is_directory(dir)) continue;
        for (const auto& entry : fs::recursive_directory_iterator(dir)) {
            std::string ext = entry.path().extension().u8string();
            std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            if (!entry.is_regular_file() || ext != ".png" || !seen.insert(entry.path().u8string()).second) continue;
            TextureAtlas::Image image;
            image.name = entry.path().u8string();
            if (PngSize(entry.path(), image.width, image.height)) images.push_back(image);
        }
    }
    return images;
}

bool Overlap(const TextureAtlas::Spot& a, const TextureAtlas::Spot& b, int pad) {
    return a.page == b.page && a.x - pad < b.x + b.width + pad && b.x - pad < a.x + a.width + pad &&
           a.y - pad < b.y + b.height + pad && b.y - pad < a.y + a.height + pad;
}

}  // namespace

TEST(TextureAtlasTest, PackShelvesFitsAllSpritesOfEachGame) {
    const std::string source = RPGENGINE_SOURCE_DIR;
    for (const std::string& root : {source + "/Resources", source + "/games/lost_property/Resources",
                                   source + "/games/sample/Resources"}) {
        const auto images = SpritesOf(root);
        std::vector<std::string> errors;
        const auto layout = TextureAtlas::PackShelves(images, TextureAtlas::PAGE_SIZE, TextureAtlas::PADDING, errors);
        EXPECT_TRUE(errors.empty()) << root << ": " << (errors.empty() ? "" : errors[0]);
        EXPECT_LE(layout.pages, 1) << root << ": every sprite on one 2048x2048 page";
        ASSERT_EQ(layout.spots.size(), images.size());
        for (size_t i = 0; i < images.size(); ++i) {
            const auto& s = layout.spots[i];
            ASSERT_TRUE(s.Placed()) << images[i].name;
            EXPECT_EQ(s.width, images[i].width);
            EXPECT_EQ(s.height, images[i].height);
            EXPECT_GE(s.x - TextureAtlas::PADDING, 0);
            EXPECT_GE(s.y - TextureAtlas::PADDING, 0);
            EXPECT_LE(s.x + s.width + TextureAtlas::PADDING, TextureAtlas::PAGE_SIZE);
            EXPECT_LE(s.y + s.height + TextureAtlas::PADDING, TextureAtlas::PAGE_SIZE);
        }
        for (size_t i = 0; i < images.size(); ++i)
            for (size_t j = i + 1; j < images.size(); ++j)
                ASSERT_FALSE(Overlap(layout.spots[i], layout.spots[j], TextureAtlas::PADDING))
                    << images[i].name << " and " << images[j].name;
    }
}

TEST(TextureAtlasTest, PaddingExtrudesEdges) {
    // A 2x2 picture: red, green / blue, white; one pixel around it repeats its edges.
    const std::vector<std::uint8_t> rgba = {255, 0, 0, 255, 0, 255, 0, 255, 0, 0, 255, 255, 255, 255, 255, 128};
    const auto padded = TextureAtlas::Padded(rgba.data(), 2, 2, 1);
    ASSERT_EQ(padded.size(), 4u * 4u * 4u);
    auto at = [&](int x, int y) { return std::vector<std::uint8_t>(padded.begin() + (y * 4 + x) * 4, padded.begin() + (y * 4 + x) * 4 + 4); };
    const std::vector<std::uint8_t> red = {255, 0, 0, 255}, green = {0, 255, 0, 255}, blue = {0, 0, 255, 255},
                                    white = {255, 255, 255, 128};
    EXPECT_EQ(at(1, 1), red);   // the picture itself
    EXPECT_EQ(at(2, 2), white);
    EXPECT_EQ(at(0, 0), red);   // corners repeat the corners
    EXPECT_EQ(at(3, 0), green);
    EXPECT_EQ(at(0, 3), blue);
    EXPECT_EQ(at(3, 3), white);
    EXPECT_EQ(at(1, 0), red);   // edges repeat the edges
    EXPECT_EQ(at(3, 1), green);
    EXPECT_EQ(at(2, 3), white);
}

TEST(TextureAtlasTest, TooLargeImageNamesFile) {
    std::vector<std::string> errors;
    const auto layout = TextureAtlas::PackShelves({{"props/Huge.png", 3000, 10}, {"tiles/Grass.png", 16, 16}}, 2048, 1, errors);
    ASSERT_EQ(errors.size(), 1u);
    EXPECT_NE(errors[0].find("props/Huge.png"), std::string::npos) << errors[0];
    EXPECT_NE(errors[0].find("3000x10"), std::string::npos) << errors[0];
    EXPECT_FALSE(layout.spots[0].Placed());   // drawn on its own
    EXPECT_TRUE(layout.spots[1].Placed());
    // Exactly a page with its padding fits; a pixel more doesn't.
    errors.clear();
    TextureAtlas::PackShelves({{"a.png", 2046, 2046}}, 2048, 1, errors);
    EXPECT_TRUE(errors.empty());
    TextureAtlas::PackShelves({{"b.png", 2047, 1}}, 2048, 1, errors);
    EXPECT_EQ(errors.size(), 1u);
}

TEST(TextureAtlasTest, TexelFetchCoordsMatchNearest) {
    // GL_NEAREST with clamped edges on a picture w texels wide, as the GPU picks it: u cut to
    // 22 bits after the point, then floor(u * w) exactly, kept in 0..w-1. On and next to every
    // texel's edge (as floats), TexelAt picks the same.
    const auto nearest = [](float u, int w) {
        const double cut = std::floor(static_cast<double>(u) * 4194304.0) / 4194304.0;   // exact in a double
        return std::clamp(static_cast<int>(std::floor(cut * w)), 0, w - 1);
    };
    for (const int w : {7, 16, 24, 27, 79, 105, 336}) {
        for (int i = 0; i <= w; ++i) {
            const float edge = static_cast<float>(i) / static_cast<float>(w);
            for (const float u : {std::nextafter(edge, -1.0f), edge, std::nextafter(edge, 2.0f)}) {
                const int texel = nearest(std::clamp(u, 0.0f, 1.0f), w);
                EXPECT_EQ(TextureAtlas::TexelAt({u, u}, {w, w}), glm::ivec2(texel, texel)) << "w " << w << " u " << u;
            }
            if (i < w) {   // a texel's centre is that texel
                const float centre = (static_cast<float>(i) + 0.5f) / static_cast<float>(w);
                EXPECT_EQ(TextureAtlas::TexelAt({centre, centre}, {w, w}), glm::ivec2(i, i));
            }
        }
        EXPECT_EQ(TextureAtlas::TexelAt({1.0f, 1.0f}, {w, w}), glm::ivec2(w - 1, w - 1));   // the far edge stays inside
        EXPECT_EQ(TextureAtlas::TexelAt({-0.001f, -0.001f}, {w, w}), glm::ivec2(0, 0));
    }
}

TEST(TextureAtlasTest, ToRgbaKeepsTheBytesPtsdUploads) {
    // One row of two pixels, padded to a pitch of 8 for 24-bit.
    const std::vector<std::uint8_t> bgr = {1, 2, 3, 4, 5, 6, 0, 0};
    EXPECT_EQ(TextureAtlas::ToRgba(bgr.data(), 2, 1, 8, TextureAtlas::Bytes::BGR),
              (std::vector<std::uint8_t>{3, 2, 1, 255, 6, 5, 4, 255}));
    EXPECT_EQ(TextureAtlas::ToRgba(bgr.data(), 2, 1, 8, TextureAtlas::Bytes::RGB),
              (std::vector<std::uint8_t>{1, 2, 3, 255, 4, 5, 6, 255}));
    const std::vector<std::uint8_t> bgra = {1, 2, 3, 9, 4, 5, 6, 0};   // the fourth byte is the alpha PTSD uploads
    EXPECT_EQ(TextureAtlas::ToRgba(bgra.data(), 2, 1, 8, TextureAtlas::Bytes::BGRA),
              (std::vector<std::uint8_t>{3, 2, 1, 9, 6, 5, 4, 0}));
    EXPECT_EQ(TextureAtlas::ToRgba(bgra.data(), 1, 2, 4, TextureAtlas::Bytes::RGBA), bgra);
}

TEST(TextureAtlasTest, TexelAtCutsLikeTheTextureUnit) {
    // Pixels a run of PTSD on an Intel Iris Xe drew (phase 36): 27 texels high, uv just above
    // 4/27 as a float, so floor(uv * 27) in floats is 4, but the texture unit read texel 3;
    // just below 4/27 it read 3 too. 16 high, exactly 2/16: texel 2.
    EXPECT_EQ(TextureAtlas::TexelAt({0.14814814925193787f, 0.14814814925193787f}, {27, 27}), glm::ivec2(3, 3));
    EXPECT_EQ(TextureAtlas::TexelAt({0.14814811944961548f, 0.14814811944961548f}, {27, 27}), glm::ivec2(3, 3));
    EXPECT_EQ(TextureAtlas::TexelAt({0.125f, 0.125f}, {16, 16}), glm::ivec2(2, 2));
}
