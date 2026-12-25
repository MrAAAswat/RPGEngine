#ifndef GAME_SETTINGS_HPP
#define GAME_SETTINGS_HPP

#include "PresentRect.hpp"

#include <functional>
#include <nlohmann/json.hpp>
#include <string>
#include <vector>

// How the game's window looks: settings.json's "display" object.
struct DisplaySettings {
    bool fullscreen = false;   // the whole screen (the desktop's resolution)
    bool vsync = true;         // wait for the screen between frames
    // How the 1280x720 picture fills the window: "fit" (as large as fits)
    // or "integer" (whole multiples only, sharpest).
    ScaleMode scale = ScaleMode::FIT;
    // The window's size when it isn't fullscreen; 0 = the largest whole
    // multiple of 1280x720 that fits on the screen.
    int width = 0, height = 0;

    nlohmann::json ToJson() const;
    // Fields that are missing keep their defaults; a wrong one is named in
    // `errors` ("settings.json: display.scale: ...") and keeps its default.
    static DisplaySettings FromJson(const nlohmann::json& display, std::vector<std::string>& errors);
    bool operator==(const DisplaySettings& o) const {
        return fullscreen == o.fullscreen && vsync == o.vsync && scale == o.scale && width == o.width &&
               height == o.height;
    }
    bool operator!=(const DisplaySettings& o) const { return !(*this == o); }
};

// Global, persistent player preferences (stored in settings.json next to the
// save slots). Call Load() once at startup; setters apply immediately.
class GameSettings {
public:
    static void Load();
    static void Save();

    // Volume is a percentage, 0-100.
    static constexpr int DEFAULT_VOLUME = 50;
    static int  GetVolume() { return s_Volume; }
    static void SetVolume(int percent);

    // Push the current volume to SDL_mixer (music + every SFX channel).
    static void ApplyVolume();
    // Whether SDL_mixer has opened an audio device (false headless and on CI).
    static bool AudioIsOpen();

    // The window (main applies it: SetDisplayHook).
    static const DisplaySettings& Display() { return s_Display; }
    // Changes it (not saved until Save) and tells the hook.
    static void SetDisplay(const DisplaySettings& display);
    // Called by SetDisplay; main's puts the change on the window.
    static void SetDisplayHook(std::function<void(const DisplaySettings&)> hook) { s_DisplayHook = std::move(hook); }

private:
    // settings.json in the per-user folder.
    static std::string FilePath();
    static inline int s_Volume = DEFAULT_VOLUME;
    static inline DisplaySettings s_Display;
    static inline std::function<void(const DisplaySettings&)> s_DisplayHook;
};

#endif
