#ifndef GAME_SETTINGS_HPP
#define GAME_SETTINGS_HPP

#include <string>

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

private:
    // settings.json in the per-user folder.
    static std::string FilePath();
    static inline int s_Volume = DEFAULT_VOLUME;
};

#endif
