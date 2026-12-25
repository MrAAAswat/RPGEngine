#include "GameSettings.hpp"
#include "ResourcePaths.hpp"
#include "Util/BGM.hpp"
#include "Util/Logger.hpp"

#include <algorithm>
#include <fstream>
#include <nlohmann/json.hpp>

using json = nlohmann::json;

std::string GameSettings::FilePath() {
    return ResourcePaths::UserFile("settings.json");
}

void GameSettings::Load() {
    std::ifstream f(FilePath());
    if (f.is_open()) {
        try {
            json j;
            f >> j;
            s_Volume = std::clamp(j.value("volume", s_Volume), 0, 100);
            if (j.contains("display")) {
                std::vector<std::string> errors;
                s_Display = DisplaySettings::FromJson(j["display"], errors);
                for (const auto& error : errors) LOG_WARN("GameSettings: {}", error);
            }
        } catch (const std::exception& e) {
            LOG_WARN("GameSettings: could not parse {}: {}", FilePath(), e.what());
        }
    }
    ApplyVolume();
}

void GameSettings::Save() {
    json j;
    j["volume"] = s_Volume;
    j["display"] = s_Display.ToJson();
    std::ofstream f(FilePath());
    if (!f.is_open()) {
        LOG_ERROR("GameSettings: could not write {}", FilePath());
        return;
    }
    f << j.dump(4);
}

void GameSettings::SetVolume(int percent) {
    s_Volume = std::clamp(percent, 0, 100);
    ApplyVolume();
}

bool GameSettings::AudioIsOpen() {
    return Mix_QuerySpec(nullptr, nullptr, nullptr) != 0;
}

void GameSettings::ApplyVolume() {
    // Without an audio device (CI, some VMs) SDL_mixer never opened, and its
    // volume calls divide by zero. The game runs silent instead.
    if (!AudioIsOpen()) {
        static bool logged = false;
        if (!logged) LOG_WARN("GameSettings: audio is not open; volume not applied (no sound)");
        logged = true;
        return;
    }
    int mixVol = s_Volume * MIX_MAX_VOLUME / 100;
    Mix_VolumeMusic(mixVol);
    Mix_Volume(-1, mixVol);   // all SFX channels
}

void GameSettings::SetDisplay(const DisplaySettings& display) {
    s_Display = display;
    if (s_DisplayHook) s_DisplayHook(s_Display);
}

json DisplaySettings::ToJson() const {
    return {{"fullscreen", fullscreen}, {"vsync", vsync}, {"scale", ScaleModeName(scale)}, {"width", width},
            {"height", height}};
}

DisplaySettings DisplaySettings::FromJson(const json& display, std::vector<std::string>& errors) {
    DisplaySettings d;
    auto problem = [&](const std::string& field, const std::string& what) {
        errors.push_back("settings.json: display." + field + ": " + what);
    };
    if (!display.is_object()) {
        errors.push_back("settings.json: display: should be an object, such as {\"fullscreen\": false}");
        return d;
    }
    for (const char* field : {"fullscreen", "vsync"}) {
        if (!display.contains(field)) continue;
        if (!display[field].is_boolean()) problem(field, "should be true or false");
        else (std::string(field) == "fullscreen" ? d.fullscreen : d.vsync) = display[field].get<bool>();
    }
    if (display.contains("scale")) {
        if (!display["scale"].is_string() || !ParseScaleMode(display["scale"].get<std::string>(), d.scale))
            problem("scale", "should be \"fit\" or \"integer\"");
    }
    int size[2] = {0, 0};
    const char* sizes[2] = {"width", "height"};
    bool sizeOk = true;
    for (int i = 0; i < 2; ++i) {
        if (!display.contains(sizes[i])) continue;
        const json& v = display[sizes[i]];
        if (!v.is_number_integer() || v.get<long long>() < 0 || v.get<long long>() > 16384) {
            problem(sizes[i], "should be a whole number of pixels, 0 (as large as fits) to 16384");
            sizeOk = false;
        } else {
            size[i] = v.get<int>();
        }
    }
    if (sizeOk && (size[0] == 0) != (size[1] == 0)) {
        problem(size[0] == 0 ? "width" : "height", "is 0 while the other isn't; both 0 means as large as fits");
        sizeOk = false;
    }
    if (sizeOk) {
        d.width = size[0];
        d.height = size[1];
    }
    return d;
}
