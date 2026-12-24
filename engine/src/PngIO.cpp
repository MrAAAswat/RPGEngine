#include "PngIO.hpp"

#include <SDL_image.h>
#include <cstring>

namespace fs = std::filesystem;

namespace {

LoadedImage LoadFile(const std::string& path) {
    LoadedImage out;
    SDL_Surface* surface = IMG_Load(path.c_str());
    if (!surface) {
        out.problem = "can't load " + path + ": " + IMG_GetError();
        return out;
    }
    out.sdlFormat = surface->format->format;
    out.problem = PngIO::GameCanDraw(out.sdlFormat, surface->w);

    SDL_Surface* argb = SDL_ConvertSurfaceFormat(surface, SDL_PIXELFORMAT_ARGB8888, 0);
    SDL_FreeSurface(surface);
    if (!argb) {
        out.problem = "can't convert " + path + ": " + SDL_GetError();
        return out;
    }
    out.rgba = Rgba::Blank(argb->w, argb->h);
    SDL_LockSurface(argb);
    for (int y = 0; y < argb->h; ++y)
        std::memcpy(&out.rgba.px[static_cast<size_t>(y) * argb->w],
                    static_cast<const unsigned char*>(argb->pixels) + static_cast<size_t>(y) * argb->pitch,
                    static_cast<size_t>(argb->w) * 4);
    SDL_UnlockSurface(argb);
    SDL_FreeSurface(argb);
    out.ok = true;
    return out;
}

}  // namespace

const LoadedImage& PngIO::Load(const std::string& absPath) {
    std::error_code ec;
    const auto mtime = fs::last_write_time(fs::u8path(absPath), ec);
    auto it = m_Cache.find(absPath);
    if (it != m_Cache.end()) {
        if (!ec && it->second.mtime == mtime) return it->second.image;
        // Still missing: no need to try to load it again until it appears.
        if (ec && it->second.image.missing) return it->second.image;
    }
    Cached& slot = m_Cache[absPath];
    slot.mtime = ec ? fs::file_time_type::min() : mtime;
    slot.image = LoadFile(absPath);
    slot.image.missing = !fs::exists(fs::u8path(absPath), ec);
    return slot.image;
}

std::string PngIO::GameCanDraw(uint32_t sdlFormat, int width) {
    switch (sdlFormat) {
        case SDL_PIXELFORMAT_XRGB8888:
        case SDL_PIXELFORMAT_ARGB8888:
        case SDL_PIXELFORMAT_XBGR8888:
        case SDL_PIXELFORMAT_ABGR8888:
            return "";
        case SDL_PIXELFORMAT_RGB24:
        case SDL_PIXELFORMAT_BGR24:
            if (width * 3 % 4 == 0) return "";
            return "RGB PNG " + std::to_string(width) +
                   " px wide: rows would be skewed in the game (save it with an alpha channel)";
        case SDL_PIXELFORMAT_INDEX8:
            return "grayscale PNG: the game can't draw it (save it as RGB or RGBA)";
        default:
            return std::string("pixel format ") + SDL_GetPixelFormatName(sdlFormat) + " isn't supported by the game";
    }
}

bool PngIO::SavePng(const Rgba& img, const std::string& path, std::string& error) {
    if (img.w <= 0 || img.h <= 0) {
        error = "can't save an empty image to " + path;
        return false;
    }
    std::vector<uint32_t> pixels = img.px;   // SDL wants a non-const buffer
    SDL_Surface* surface = SDL_CreateRGBSurfaceWithFormatFrom(pixels.data(), img.w, img.h, 32, img.w * 4,
                                                              SDL_PIXELFORMAT_ARGB8888);
    if (!surface) {
        error = std::string("can't make an image for ") + path + ": " + SDL_GetError();
        return false;
    }
    const std::string tmp = path + ".tmp";
    const bool saved = IMG_SavePNG(surface, tmp.c_str()) == 0;
    SDL_FreeSurface(surface);
    if (!saved) {
        error = "can't write " + tmp + ": " + IMG_GetError();
        return false;
    }
    std::error_code ec;
    fs::rename(fs::u8path(tmp), fs::u8path(path), ec);
    if (ec) {
        error = "can't replace " + path + ": " + ec.message();
        fs::remove(fs::u8path(tmp), ec);
        return false;
    }
    return true;
}

fs::file_time_type PngIO::NewestMtime(const std::vector<std::string>& paths) {
    auto newest = fs::file_time_type::min();
    for (const auto& path : paths) {
        std::error_code ec;
        const auto t = fs::last_write_time(fs::u8path(path), ec);
        if (!ec && t > newest) newest = t;
    }
    return newest;
}
