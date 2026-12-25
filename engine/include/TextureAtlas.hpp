#pragma once
// The map's pictures packed onto a few big textures ("pages"), so that one draw call can
// draw many of them (phase 36). Pure: where each picture goes, its pixels as they go there,
// and which of its texels the map's shader reads; SpriteBatch makes the GL textures.
//
// The shader reads a picture's texels with texelFetch at TexelAt(uv, size) from the corner
// where its pixels start, never with a coordinate across the whole page: so the texel it
// picks is the one GL_NEAREST picks on the picture's own texture (as TexelAt says, kept
// inside the picture), and a neighbour on the page can't bleed in.
#include <glm/vec2.hpp>

#include <cstdint>
#include <string>
#include <vector>

namespace TextureAtlas {

constexpr int PAGE_SIZE = 2048;   // 16 MB of RGBA a page
constexpr int PADDING = 1;        // each picture's edge pixels repeated around it

struct Image {
    std::string name;   // for errors: its file
    int width = 0, height = 0;
};

// Where a picture's own pixels start on its page (inside its padding), and its size.
struct Spot {
    int page = -1;   // -1: on no page (drawn on its own)
    int x = 0, y = 0, width = 0, height = 0;
    bool Placed() const { return page >= 0; }
};

// One page filled in shelves: rows as tall as their tallest picture, filled left to right,
// pictures taking the place they are given in.
class Shelves {
public:
    Shelves(int pageSize, int padding) : m_Size(pageSize), m_Padding(padding) {}
    // Where a picture this big goes (its own pixels' corner); false once the page is full.
    bool Place(int width, int height, int& x, int& y);
    // Whether it fits on an empty page at all.
    bool Fits(int width, int height) const;

private:
    int m_Size, m_Padding;
    int m_X = 0, m_Y = 0, m_ShelfHeight = 0;
};

struct Layout {
    std::vector<Spot> spots;   // one per image given, in their order
    int pages = 0;
};

// Every picture on as few pages as shelves give, tallest first (then in the order given).
// One too big for a page is left out (its spot's page is -1) and named in `errors` with its
// size and the page's.
Layout PackShelves(const std::vector<Image>& images, int pageSize, int padding, std::vector<std::string>& errors);

// `rgba` (width x height, top row first) with its edge pixels repeated `padding` times on
// every side: (width + 2 padding) x (height + 2 padding), what goes on the page around a spot.
std::vector<std::uint8_t> Padded(const std::uint8_t* rgba, int width, int height, int padding);

// The pixel layouts PTSD uploads as they are (Core::SdlFormatToGlFormat), by byte order.
enum class Bytes { RGB, BGR, RGBA, BGRA };
// Rows of `pitch` bytes in that order as RGBA, top row first; the fourth byte of a 32-bit
// layout is kept as it is (PTSD uploads it as the alpha), a 24-bit one gets 255.
std::vector<std::uint8_t> ToRgba(const std::uint8_t* pixels, int width, int height, int pitch, Bytes bytes);

// The texel of a picture `size` big that the map's shader reads at `uv` (0 to 1 across the
// picture, as the quad's corners give it), as GL_NEAREST with clamped edges picks it on the
// picture's own texture: uv cut to TEXEL_BITS bits after the point, then floor(uv * size)
// exactly, kept inside the picture. The GPU's texture unit works so (measured on an Intel
// Iris Xe, phase 36: no misses over 61,772 pixels on a texel's edge); floor(uv * size) in
// floats picks the other texel on about one edge pixel in fifteen.
constexpr int TEXEL_BITS = 22;
glm::ivec2 TexelAt(glm::vec2 uv, glm::ivec2 size);

}  // namespace TextureAtlas
