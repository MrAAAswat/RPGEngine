#include "TextureAtlas.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numeric>

namespace TextureAtlas {

bool Shelves::Fits(int width, int height) const {
    return width > 0 && height > 0 && width + 2 * m_Padding <= m_Size && height + 2 * m_Padding <= m_Size;
}

bool Shelves::Place(int width, int height, int& x, int& y) {
    if (!Fits(width, height)) return false;
    const int w = width + 2 * m_Padding, h = height + 2 * m_Padding;
    if (m_X + w > m_Size) {   // the next shelf
        m_Y += m_ShelfHeight;
        m_X = 0;
        m_ShelfHeight = 0;
    }
    if (m_Y + h > m_Size) return false;
    x = m_X + m_Padding;
    y = m_Y + m_Padding;
    m_X += w;
    m_ShelfHeight = std::max(m_ShelfHeight, h);
    return true;
}

Layout PackShelves(const std::vector<Image>& images, int pageSize, int padding, std::vector<std::string>& errors) {
    Layout layout;
    layout.spots.resize(images.size());
    std::vector<size_t> order(images.size());
    std::iota(order.begin(), order.end(), size_t{0});
    std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) { return images[a].height > images[b].height; });
    std::vector<Shelves> pages;
    for (const size_t i : order) {
        const Image& image = images[i];
        const Shelves empty(pageSize, padding);
        if (!empty.Fits(image.width, image.height)) {
            errors.push_back(image.name + ": " + std::to_string(image.width) + "x" + std::to_string(image.height) +
                             " is too big for a " + std::to_string(pageSize) + "x" + std::to_string(pageSize) +
                             " texture page (with " + std::to_string(padding) + " px around it)");
            continue;
        }
        Spot& spot = layout.spots[i];
        spot.width = image.width;
        spot.height = image.height;
        if (pages.empty() || !pages.back().Place(image.width, image.height, spot.x, spot.y)) {
            pages.emplace_back(pageSize, padding);
            pages.back().Place(image.width, image.height, spot.x, spot.y);
        }
        spot.page = static_cast<int>(pages.size()) - 1;
    }
    layout.pages = static_cast<int>(pages.size());
    return layout;
}

std::vector<std::uint8_t> Padded(const std::uint8_t* rgba, int width, int height, int padding) {
    const int w = width + 2 * padding, h = height + 2 * padding;
    std::vector<std::uint8_t> out(static_cast<size_t>(w) * h * 4);
    for (int y = 0; y < h; ++y) {
        const int sy = std::clamp(y - padding, 0, height - 1);
        for (int x = 0; x < w; ++x) {
            const int sx = std::clamp(x - padding, 0, width - 1);
            const std::uint8_t* from = rgba + (static_cast<size_t>(sy) * width + sx) * 4;
            std::copy(from, from + 4, out.begin() + (static_cast<size_t>(y) * w + x) * 4);
        }
    }
    return out;
}

std::vector<std::uint8_t> ToRgba(const std::uint8_t* pixels, int width, int height, int pitch, Bytes bytes) {
    std::vector<std::uint8_t> out(static_cast<size_t>(width) * height * 4);
    const int size = bytes == Bytes::RGB || bytes == Bytes::BGR ? 3 : 4;
    const bool swap = bytes == Bytes::BGR || bytes == Bytes::BGRA;
    for (int y = 0; y < height; ++y) {
        const std::uint8_t* row = pixels + static_cast<size_t>(y) * pitch;
        for (int x = 0; x < width; ++x) {
            const std::uint8_t* p = row + static_cast<size_t>(x) * size;
            std::uint8_t* o = out.data() + (static_cast<size_t>(y) * width + x) * 4;
            o[0] = swap ? p[2] : p[0];
            o[1] = p[1];
            o[2] = swap ? p[0] : p[2];
            o[3] = size == 4 ? p[3] : 255;
        }
    }
    return out;
}

glm::ivec2 TexelAt(glm::vec2 uv, glm::ivec2 size) {
    // As the shader's Texel: in integers, so no float rounds the product.
    const auto texel = [](float u, int n) {
        const auto fixedU = static_cast<std::uint64_t>(std::clamp(u, 0.0f, 1.0f) * static_cast<float>(1 << TEXEL_BITS));
        const auto t = static_cast<int>((fixedU * static_cast<std::uint64_t>(n)) >> TEXEL_BITS);
        return std::clamp(t, 0, n - 1);
    };
    return {texel(uv.x, size.x), texel(uv.y, size.y)};
}

}  // namespace TextureAtlas
