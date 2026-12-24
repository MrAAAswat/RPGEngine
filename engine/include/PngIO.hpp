#pragma once
// Loading and saving PNGs without a window (SDL_image only; SDL_Init is not
// needed), and the check for images the game can't draw. The map preview is
// the only user; it reads images through ImageSource so tests can use fakes.
#include "Raster.hpp"

#include <cstdint>
#include <filesystem>
#include <string>
#include <unordered_map>
#include <vector>

struct LoadedImage {
    Rgba rgba;               // converted to 0xAARRGGBB, whatever the file's format
    uint32_t sdlFormat = 0;  // the format SDL_image gave, which is what the game sees
    std::string problem;     // "" = fine; why it can't be loaded or drawn by the game
    bool ok = false;         // the pixels loaded (a problem image can still be ok)
    bool missing = false;    // there is no such file (a corrupt one isn't missing)
};

class ImageSource {
public:
    virtual ~ImageSource() = default;
    // Cached per path; the reference stays valid until the next Load of that path.
    virtual const LoadedImage& Load(const std::string& absPath) = 0;
};

class PngIO : public ImageSource {
public:
    // Reloads a file whose modification time changed since it was cached. A
    // missing file stays missing (without trying to load it) until it appears.
    const LoadedImage& Load(const std::string& absPath) override;

    // "" if the game can draw an image of this SDL pixel format and width;
    // otherwise why not. Matches PTSD's Core::SdlFormatToGlFormat, plus RGB rows
    // that aren't a multiple of 4 bytes (PTSD sets no GL_UNPACK_ALIGNMENT).
    static std::string GameCanDraw(uint32_t sdlFormat, int width);

    // Writes `path`.tmp and renames it over `path` in one step, so a reader
    // never sees a missing or half-written file.
    static bool SavePng(const Rgba& img, const std::string& path, std::string& error);

    // The newest modification time of the files that exist (the minimum time if none do).
    static std::filesystem::file_time_type NewestMtime(const std::vector<std::string>& paths);

private:
    struct Cached {
        std::filesystem::file_time_type mtime;
        LoadedImage image;
    };
    std::unordered_map<std::string, Cached> m_Cache;
};
