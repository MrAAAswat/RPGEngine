#include "Lighting.hpp"

#include "GameConfig.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>

using json = nlohmann::json;

namespace {
std::string Number(double v) { return json(v).dump(); }

// A number in [lo, hi] at j[key], or the default with an error.
void ReadNumber(const json& j, const char* key, float lo, float hi, float& out, const std::string& where,
                std::vector<std::string>& errors) {
    if (!j.contains(key)) return;
    const json& v = j[key];
    if (!v.is_number() || v.get<double>() < lo || v.get<double>() > hi) {
        errors.push_back(where + "." + key + ": expected a number from " + Number(lo) + " to " + Number(hi) + ", got " +
                         v.dump());
        return;
    }
    out = v.get<float>();
}

void ReadColor(const json& j, const char* key, float out[3], const std::string& where, std::vector<std::string>& errors) {
    if (!j.contains(key)) return;
    const json& t = j[key];
    bool ok = t.is_array() && t.size() == 3;
    for (size_t i = 0; ok && i < 3; ++i) ok = t[i].is_number() && t[i].get<double>() >= 0 && t[i].get<double>() <= 1;
    if (!ok) {
        errors.push_back(where + "." + key + ": expected [r, g, b] with each from 0 to 1, got " + t.dump());
        return;
    }
    for (int i = 0; i < 3; ++i) out[i] = t[i].get<float>();
}

void UnknownFields(const json& j, const std::vector<std::string>& known, const std::string& where,
                   std::vector<std::string>& errors) {
    std::string list;
    for (const auto& k : known) list += (list.empty() ? "" : ", ") + k;
    for (const auto& [key, value] : j.items())
        if (std::find(known.begin(), known.end(), key) == known.end())
            errors.push_back(where + ": unknown field \"" + key + "\" (" + list + ")");
}

Ambient ReadAmbient(const json& j, Ambient ambient, const std::string& where, std::vector<std::string>& errors) {
    ReadNumber(j, "ambient", 0, 1, ambient.level, where, errors);
    ReadColor(j, "color", ambient.color, where, errors);
    return ambient;
}

// A whole number from 0 to 1 for (seed, step), the same on every platform.
float Hash(uint32_t seed, uint32_t step) {
    uint32_t h = seed * 0x9E3779B1u ^ (step + 0x7F4A7C15u) * 0x85EBCA77u;
    h ^= h >> 15;
    h *= 0x2C1B3C6Du;
    h ^= h >> 12;
    h *= 0x297A2D39u;
    h ^= h >> 15;
    return static_cast<float>(h >> 8) / 16777215.0f;
}
}  // namespace

Lighting Lighting::Parse(const json& j, const std::string& where, std::vector<std::string>& errors) {
    Lighting lighting;
    if (!j.is_object()) {
        errors.push_back(where + ": expected an object");
        return lighting;
    }
    UnknownFields(j, {"mode", "ambient", "color", "maps"}, where, errors);
    const json mode = j.value("mode", json("on"));
    if (mode == "on") lighting.on = true;
    else if (mode != "off") errors.push_back(where + ".mode: expected \"on\" or \"off\", got " + mode.dump());
    lighting.ambient = ReadAmbient(j, lighting.ambient, where, errors);
    if (j.contains("maps")) {
        const json& maps = j["maps"];
        if (!maps.is_object()) {
            errors.push_back(where + ".maps: expected an object of map names, each with {} or its own ambient and color, got " +
                             maps.dump());
        } else {
            lighting.everyMap = false;
            for (const auto& [name, value] : maps.items()) {
                const std::string at = where + ".maps." + name;
                if (!value.is_object()) {
                    errors.push_back(at + ": expected {} or {\"ambient\": ..., \"color\": [r, g, b]}, got " + value.dump());
                    continue;
                }
                UnknownFields(value, {"ambient", "color"}, at, errors);
                lighting.maps[name] = ReadAmbient(value, lighting.ambient, at, errors);
            }
        }
    }
    return lighting;
}

Lighting Lighting::FromDisplay(const json& display, std::vector<std::string>& errors) {
    if (!display.is_object() || !display.contains("lighting")) return {};
    return Parse(display["lighting"], "display.json: lighting", errors);
}

Lighting Lighting::Load(const std::string& path, std::vector<std::string>& errors) {
    std::ifstream file(path);
    if (!file.is_open()) return {};
    try {
        return FromDisplay(json::parse(file), errors);
    } catch (const json::exception& e) {
        errors.push_back(std::string("display.json: ") + e.what());
        return {};
    }
}

std::optional<Ambient> Lighting::For(const std::string& map) const {
    if (!on) return std::nullopt;
    if (everyMap) return ambient;
    const auto it = maps.find(map);
    if (it == maps.end()) return std::nullopt;
    return it->second;
}

LightSource LightSource::Parse(const json& j, const std::string& where, std::vector<std::string>& errors) {
    LightSource light;
    if (!j.is_object()) {
        errors.push_back(where + ": expected {\"radius\": cells, \"color\": [r, g, b], \"intensity\", \"flicker\", \"at\"}, got " +
                         j.dump());
        return light;
    }
    UnknownFields(j, {"radius", "color", "intensity", "flicker", "at"}, where, errors);
    ReadNumber(j, "radius", 0.25f, 32, light.radius, where, errors);
    ReadColor(j, "color", light.color, where, errors);
    ReadNumber(j, "intensity", 0, 4, light.intensity, where, errors);
    ReadNumber(j, "flicker", 0, 1, light.flicker, where, errors);
    if (j.contains("at")) {
        const json& a = j["at"];
        bool ok = a.is_array() && a.size() == 2;
        for (size_t i = 0; ok && i < 2; ++i) ok = a[i].is_number() && std::abs(a[i].get<double>()) <= 32;
        if (!ok) errors.push_back(where + ".at: expected [x, y] in cells from the picture's middle, each from -32 to 32, got " +
                                  a.dump());
        else for (int i = 0; i < 2; ++i) light.at[i] = a[i].get<float>();
    }
    return light;
}

namespace LightMaths {

float Falloff(float distanceSquared, float radius) {
    const float t = distanceSquared / (radius * radius);
    if (t >= 1.0f) return 0.0f;
    const float u = 1.0f - t;
    return u * u;
}

float Flicker(float flicker, float timeMs, uint32_t seed) {
    if (flicker <= 0.0f) return 1.0f;
    const float steps = std::max(timeMs, 0.0f) / 120.0f;
    const float whole = std::floor(steps), part = steps - whole;
    const auto step = static_cast<uint32_t>(whole);
    const float s = part * part * (3.0f - 2.0f * part);
    const float noise = Hash(seed, step) + (Hash(seed, step + 1) - Hash(seed, step)) * s;
    return 1.0f - flicker * noise;
}

uint32_t SeedOf(int x, int y) {
    return static_cast<uint32_t>(x) * 73856093u ^ static_cast<uint32_t>(y) * 19349663u;
}

LitPoint Place(const LightSource& light, glm::vec2 middle, float timeMs, uint32_t seed) {
    LitPoint p;
    const float cell = GameConfig::EFFECTIVE_TILE_SIZE;
    p.x = middle.x + light.at[0] * cell;
    p.y = middle.y - light.at[1] * cell;
    p.radius = light.radius * cell;
    const float k = light.intensity * Flicker(light.flicker, timeMs, seed);
    for (int i = 0; i < 3; ++i) p.rgb[i] = light.color[i] * k;
    return p;
}

void At(const Ambient& ambient, const std::vector<LitPoint>& lights, float x, float y, float out[3]) {
    for (int i = 0; i < 3; ++i) out[i] = ambient.level * ambient.color[i];
    for (const LitPoint& l : lights) {
        const float dx = x - l.x, dy = y - l.y;
        const float f = Falloff(dx * dx + dy * dy, l.radius);
        if (f <= 0.0f) continue;
        for (int i = 0; i < 3; ++i) out[i] += l.rgb[i] * f;
    }
    for (int i = 0; i < 3; ++i) out[i] = std::clamp(out[i], 0.0f, 1.0f);
}

int Multiply(int channel, float light) {
    // The light map is stored in 8 bits (the GL pass's framebuffer), then multiplied in.
    const long level = std::lround(std::clamp(light, 0.0f, 1.0f) * 255.0f);
    return static_cast<int>((channel * level + 127) / 255);
}

}  // namespace LightMaths
